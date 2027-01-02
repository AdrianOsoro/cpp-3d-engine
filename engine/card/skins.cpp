#include "engine/card/skins.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>

#include "engine/base/log.hpp"
#include "engine/render/packed_corner.hpp"

namespace engine {

namespace {

constexpr std::uint32_t kSkinComp[] =
#include "skin.comp.inc"
    ;
constexpr std::uint32_t kAtOnce = 64;  // corners, as skin.comp says
constexpr std::size_t kMostGroups = 65'535;  // each way, in one call: every card can do that many, and SDL does not tell of more
// In one buffer: twice as many, and its size in bytes would not fit SDL's 32 bits any more and begin again from 0.
constexpr std::size_t kMostCorners = std::size_t{1} << 26, kMostBones = kMostCorners;
static_assert(kMostCorners * sizeof(CardCorner) <= 0xffffffffU && kMostBones * sizeof(Placement) <= 0xffffffffU);

}  // namespace

SkinProgram::SkinProgram(SDL_GPUDevice* device) {
    SDL_GPUComputePipelineCreateInfo info{};
    info.code = reinterpret_cast<const Uint8*>(kSkinComp);
    info.code_size = sizeof(kSkinComp);
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    info.num_readonly_storage_buffers = 3;
    info.num_readwrite_storage_buffers = 1;
    info.num_uniform_buffers = 1;
    info.threadcount_x = kAtOnce, info.threadcount_y = info.threadcount_z = 1;
    bends = make_computer(device, "corners that follow bones", info);
}

Skins::Kept Skins::keep(SDL_GPUDevice* device, const Shape& shape) {
    if (shape.corners.size() > kMostGroups * kAtOnce) {
        throw std::invalid_argument("a shape that bends with bones has " + std::to_string(shape.corners.size()) + " corners, and the graphics card can move " + std::to_string(kMostGroups * kAtOnce));
    }
    Kept kept;
    kept.corners = filled(device, "skin of a shape", SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ, std::as_bytes(std::span(shape.skin)));
    std::vector<std::pair<Vec3, Vec3>> boxes;
    const auto each = [&](auto what) {
        for (std::size_t i = 0; i < shape.skin.size(); ++i) {
            for (std::size_t k = 0; k < 4; ++k) {
                if (shape.skin[i].shares[k] > 0) {
                    what(shape.skin[i].bones[k], shape.corners[i].at);
                }
            }
        }
    };
    each([&](std::uint8_t bone, Vec3 at) {
        if (bone >= boxes.size()) {
            boxes.resize(std::size_t{bone} + 1, {Vec3{1e30F, 1e30F, 1e30F}, Vec3{-1e30F, -1e30F, -1e30F}});
        }
        auto& [low, high] = boxes[bone];
        low = {std::min(low.x, at.x), std::min(low.y, at.y), std::min(low.z, at.z)}, high = {std::max(high.x, at.x), std::max(high.y, at.y), std::max(high.z, at.z)};
    });
    for (const auto& [low, high] : boxes) {
        kept.around.push_back(low.x > high.x ? Caster{.middle = {}, .radius = -1} : Caster{.middle = (low + high) * 0.5F, .radius = 0});
    }
    each([&](std::uint8_t bone, Vec3 at) { kept.around[bone].radius = std::max(kept.around[bone].radius, length(at - kept.around[bone].middle)); });
    return kept;
}

// A corner that follows several bones lies between where each of them would put it, so within the box round all of these balls.
Caster Skins::around(const Kept& kept, std::span<const Placement> bones) {
    Vec3 low{1e30F, 1e30F, 1e30F}, high = low * -1;
    for (std::size_t i = 0; i < kept.around.size(); ++i) {
        if (kept.around[i].radius < 0) {
            continue;  // nothing follows it
        }
        const Vec3 at = bones[i].put(kept.around[i].middle);
        const float r = kept.around[i].radius * largest(bones[i]);
        low = {std::min(low.x, at.x - r), std::min(low.y, at.y - r), std::min(low.z, at.z - r)}, high = {std::max(high.x, at.x + r), std::max(high.y, at.y + r), std::max(high.z, at.z + r)};
    }
    return low.x > high.x ? Caster{} : Caster{.middle = (low + high) * 0.5F, .radius = length(high - low) * 0.5F};
}

void Skins::begin(bool before) {
    jobs_.clear(), bones_.clear(), seen_.clear();
    corners_ = 0;
    if (!before) {
        seen_before_.clear();
    }
}

std::optional<std::uint32_t> Skins::add(const Kept& kept, SDL_GPUBuffer* corners, std::uint32_t many, std::span<const Placement> bones, std::size_t things, std::span<const std::uint64_t> who, std::span<const std::uint32_t> parts, std::uint32_t shape) {
    if (things * many > kMostCorners - corners_ || bones.size() > kMostBones - bones_.size()) {
        if (!told_) {
            log_warning("card", "no room for the corners of {} more things with bones, {} each: they stand as they were modelled", things, many);
            told_ = true;
        }
        return {};
    }
    const auto to = static_cast<std::uint32_t>(corners_), each = static_cast<std::uint32_t>(bones.size() / things);
    for (std::size_t from = 0; from < things; from += kMostGroups) {
        const auto before = static_cast<std::uint32_t>(from);
        jobs_.push_back({corners, kept.corners.get(), static_cast<std::uint32_t>(std::min(things - from, kMostGroups)), {many, each, static_cast<std::uint32_t>(bones_.size()) + before * each, to + before * many}});
    }
    const auto first_bone = static_cast<std::uint32_t>(bones_.size());
    bones_.insert(bones_.end(), bones.begin(), bones.end());
    for (std::size_t i = 0; i < who.size(); ++i) {
        if (who[i] != 0) {
            seen_.push_back({who[i], parts.empty() ? shape : parts[i], static_cast<std::uint32_t>(to + i * many), shape, first_bone + static_cast<std::uint32_t>(i) * each, each});
        }
    }
    corners_ += things * many;
    return to;
}

void Skins::send(SDL_GPUCommandBuffer* buffer, const SkinProgram& program) {
    if (jobs_.empty()) {
        return;
    }
    if (corners_ > room_[at_]) {
        const std::size_t more = std::bit_ceil(corners_);
        room_[at_] = 0;  // until it is there: the card may refuse it
        bent_[at_] = make_buffer(device_, "corners that follow bones", SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE | SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, static_cast<std::uint32_t>(more * sizeof(CardCorner)));
        room_[at_] = more;
    }
    if (bones_.size() > bones_room_) {
        const std::size_t more = std::bit_ceil(std::max<std::size_t>(bones_.size(), 256));
        const auto bytes = static_cast<std::uint32_t>(more * sizeof(Placement));
        bones_room_ = 0;
        bones_there_ = make_buffer(device_, "bones", SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ, bytes);
        way_ = make_transfer(device_, "bones on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, bytes);
        bones_room_ = more;
    }
    const auto bytes = static_cast<std::uint32_t>(bones_.size() * sizeof(Placement));
    // `true`: other memory, should the card still be fetching those of the last picture.
    std::memcpy(check(SDL_MapGPUTransferBuffer(device_, way_.get(), true), "the way to the graphics card"), bones_.data(), bytes);
    SDL_UnmapGPUTransferBuffer(device_, way_.get());
    {
        const CopyPass pass(buffer, "send bones");
        const SDL_GPUTransferBufferLocation from{way_.get(), 0};
        const SDL_GPUBufferRegion to{bones_there_.get(), 0, bytes};
        SDL_UploadToGPUBuffer(pass.get(), &from, &to, true);
    }
    const ComputePass pass(buffer, "move corners with their bones", bent_[at_].get());
    SDL_BindGPUComputePipeline(pass.get(), program.bends.get());
    for (const Job& job : jobs_) {
        const std::array<SDL_GPUBuffer*, 3> read{job.corners, job.skin, bones_there_.get()};
        SDL_BindGPUComputeStorageBuffers(pass.get(), 0, read.data(), static_cast<Uint32>(read.size()));
        SDL_PushGPUComputeUniformData(buffer, 0, job.numbers.data(), sizeof job.numbers);
        SDL_DispatchGPUCompute(pass.get(), (job.numbers[0] + kAtOnce - 1) / kAtOnce, job.things, 1);
    }
}

void Skins::handed_in() {
    std::ranges::sort(seen_, {}, &Seen::key);
    seen_before_.swap(seen_);
    bones_before_.swap(bones_);
    if (!jobs_.empty()) {
        at_ = 1 - at_;
    }
}

std::optional<Skins::Was> Skins::was(const Kept& kept, SDL_GPUBuffer* corners, std::uint32_t many, std::uint64_t who, std::uint32_t kind, std::uint32_t shape) {
    const auto same = std::ranges::lower_bound(seen_before_, std::pair(who, kind), {}, &Seen::key);
    if (who == 0 || same == seen_before_.end() || same->key() != std::pair(who, kind)) {
        return {};
    }
    if (same->shape == shape) {
        return Was{.again = false, .first = same->first};
    }
    if (same->each < kept.around.size()) {
        return {};
    }
    const auto first = add(kept, corners, many, std::span(bones_before_).subspan(same->bones, same->each), 1, {}, {}, shape);
    return first ? std::optional(Was{.again = true, .first = *first}) : std::nullopt;
}

}  // namespace engine

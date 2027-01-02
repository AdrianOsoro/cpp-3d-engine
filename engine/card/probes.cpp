#include "engine/card/probes.hpp"

#include <algorithm>
#include <cstring>
#include <ranges>
#include <span>
#include <utility>

#include "engine/base/profiler.hpp"
#include "engine/card/painter_parts.hpp"

namespace engine {

CardProbes::CardProbes(SDL_GPUDevice* device) : device_(device) {
    SDL_GPUSamplerCreateInfo info{};
    info.min_filter = info.mag_filter = SDL_GPU_FILTER_LINEAR;
    info.address_mode_u = info.address_mode_v = info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    mixing_ = make_sampler(device, "thrown light", info);
    make_picture({1, 1, 1});
}

void CardProbes::make_picture(const std::array<Uint32, 3>& size) {
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D_ARRAY;  // not 3D, see CardLitCells::make_picture()
    info.format = kLightFormat;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = size[0], info.height = size[1], info.layer_count_or_depth = size[2];
    info.num_levels = 1;
    picture_ = make_texture(device_, "thrown light", info);
    size_ = size;
}

// How walls lie behind the light in the same stack, point after point, see probes.glsl. A half float counts exactly only up to 2048, so a place is two of them.
void CardProbes::note(const ProbeWalls* walls) {
    walls_.clear();
    if (walls == nullptr || walls->empty()) {
        return;
    }
    constexpr std::size_t kEach = 1024, kTwo = 2;  // points for a cut, and for a piece
    const std::size_t cuts = walls->cubes().size(), pieces = cuts + kTwo * walls->cuts().size();
    const auto place = [&](std::int32_t number) {
        const std::size_t at = number >= 0 ? cuts + kTwo * static_cast<std::size_t>(number) : pieces + kTwo * static_cast<std::size_t>(~number);
        const auto high = static_cast<float>(at / kEach);
        return std::array{static_cast<Half>(number >= 0 ? high : -high - 1), static_cast<Half>(at % kEach)};
    };
    for (const std::int32_t cube : walls->cubes()) {
        const std::array<Half, 2> to = cube == ProbeWalls::kWhole ? std::array<Half, 2>{} : place(cube);
        walls_.push_back({to[0], to[1], static_cast<Half>(cube == ProbeWalls::kWhole ? 0 : 1), 0});
    }
    for (const ProbeWalls::Cut& cut : walls->cuts()) {
        const std::array<Half, 2> before = place(cut.before), behind = place(cut.behind);
        walls_.push_back({static_cast<Half>(cut.normal.x), static_cast<Half>(cut.normal.y), static_cast<Half>(cut.normal.z), static_cast<Half>(cut.far)});
        walls_.push_back({before[0], before[1], behind[0], behind[1]});
    }
    for (const ProbeShares& piece : walls->pieces()) {
        for (const std::size_t first : {0U, 4U}) {
            walls_.push_back({static_cast<Half>(piece[first]), static_cast<Half>(piece[first + 1]), static_cast<Half>(piece[first + 2]), static_cast<Half>(piece[first + 3])});
        }
    }
}

// In each picture lies what one grid has on one side at one height: first all of the fine grid, side after side, then all of the coarse one.
// Then come the walls.
void CardProbes::take(const LightProbes& light) {
    if (light.probes.empty()) {
        box_ = wide_ = {};
        to_send_.clear();
        return;
    }
    const ProbeBox none{.low = {}, .counts = {}, .apart = 1}, &wide = light.wide_probes.empty() ? none : light.wide;
    const auto larger = [](std::int32_t a, std::int32_t b) { return static_cast<Uint32>(std::max(a, b)); };
    note(light.walls);
    std::array<Uint32, 3> size{larger(light.box.counts.x, wide.counts.x), larger(light.box.counts.z, wide.counts.z), static_cast<Uint32>(light.box.counts.y + wide.counts.y) * kSides};
    const std::size_t a_picture = std::size_t{size[0]} * size[1], walls_at = a_picture * size[2] * 4;
    size[2] += static_cast<Uint32>((walls_.size() + a_picture - 1) / a_picture);
    const std::size_t numbers = std::size_t{size[0]} * size[1] * size[2] * 4;
    if (size != size_) {
        CardTransfer way = make_transfer(device_, "thrown light", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, static_cast<std::uint32_t>(numbers * sizeof(Half)));
        make_picture(size);
        way_ = std::move(way);  // only now that there are both
    }
    to_send_.assign(numbers, 0);
    std::size_t layer = 0;
    const auto put = [&](const ProbeBox& box, std::span<const Probe> probes) {
        const auto x = static_cast<std::size_t>(box.counts.x), z = static_cast<std::size_t>(box.counts.z), high = static_cast<std::size_t>(box.counts.y);
        for (std::size_t side = 0; side < kSides; ++side) {
            for (std::size_t i = 0; i < probes.size(); ++i) {
                const Vec3 bright = probes[i].light[side] * probes[i].counts;
                const std::size_t at = 4 * (((layer + side * high + i / (x * z)) * size[1] + i / x % z) * size[0] + i % x);
                to_send_[at] = static_cast<Half>(bright.x), to_send_[at + 1] = static_cast<Half>(bright.y), to_send_[at + 2] = static_cast<Half>(bright.z);
                to_send_[at + 3] = static_cast<Half>(probes[i].counts);
            }
        }
        layer += kSides * high;
    };
    put(light.box, light.probes);
    put(wide, light.wide_probes);
    std::ranges::copy(std::as_const(walls_) | std::views::join, to_send_.begin() + static_cast<std::ptrdiff_t>(walls_at));
    box_ = light.box, wide_ = wide;
}

void CardProbes::send(SDL_GPUCommandBuffer* buffer) {
    if (to_send_.empty()) {
        return;
    }
    const Timed timed("thrown light");
    const auto bytes = std::as_bytes(std::span(to_send_));
    std::memcpy(check(SDL_MapGPUTransferBuffer(device_, way_.get(), true), "the way to the graphics card"), bytes.data(), bytes.size());
    SDL_UnmapGPUTransferBuffer(device_, way_.get());
    const CopyPass pass(buffer, "send thrown light");
    for (Uint32 layer = 0; layer < size_[2]; ++layer) {
        SDL_GPUTextureTransferInfo from{};
        from.transfer_buffer = way_.get();
        from.offset = layer * size_[0] * size_[1] * 4 * static_cast<Uint32>(sizeof(Half));
        SDL_GPUTextureRegion to{};
        to.texture = picture_.get();
        to.layer = layer;
        to.w = size_[0], to.h = size_[1], to.d = 1;
        SDL_UploadToGPUTexture(pass.get(), &from, &to, false);
    }
}

void CardProbes::bind(SDL_GPURenderPass* pass, std::uint32_t slot) const {
    const SDL_GPUTextureSamplerBinding read{picture_.get(), mixing_.get()};
    SDL_BindGPUFragmentSamplers(pass, slot, &read, 1);
}

std::array<std::array<float, 4>, 4> CardProbes::frame(Place eye) const {
    if (box_.counts.x == 0) {
        return {};
    }
    const auto many = [](Int3 counts) { return Vec3{static_cast<float>(counts.x), static_cast<float>(counts.y), static_cast<float>(counts.z)}; };
    return {four(box_.low - eye, 1 / box_.apart), four(many(box_.counts), walls_.empty() ? 0.0F : 1.0F), four(wide_.low - eye, wide_.counts.x == 0 ? 0 : 1 / wide_.apart), four(many(wide_.counts), 0)};
}

}  // namespace engine

#include "engine/card/lamps.hpp"

#include <algorithm>
#include <bit>
#include <cstring>
#include <iterator>
#include <utility>

#include "engine/base/profiler.hpp"
#include "engine/card/painter_parts.hpp"

namespace engine {

Lamps::Lamps(SDL_GPUDevice* device) : device_(device) {
    make_room(lists_, sizeof(LampGrid::List) * LampGrid::kBoxes + 1024);
    make_room(places_, 1024);
}

void Lamps::make_room(OnCard& one, std::size_t bytes) {
    if (bytes <= one.room) {
        return;
    }
    const std::size_t more = std::bit_ceil(bytes);
    one.room = 0;  // until there are both: the card may refuse one, and the next picture must not count on it
    one.buffer = make_buffer(device_, one.name, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, static_cast<std::uint32_t>(more));
    one.way = make_transfer(device_, one.name, SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, static_cast<std::uint32_t>(more));
    one.room = more;
}

void Lamps::put(SDL_GPUCopyPass* pass, OnCard& one, std::span<const std::byte> first, std::span<const std::byte> then) {
    // `true`: other memory, should the card still be fetching those of the last picture.
    auto* const to = static_cast<std::byte*>(check(SDL_MapGPUTransferBuffer(device_, one.way.get(), true), "the way to the graphics card"));
    std::ranges::copy(then, std::ranges::copy(first, to).out);
    SDL_UnmapGPUTransferBuffer(device_, one.way.get());
    const SDL_GPUTransferBufferLocation from{one.way.get(), 0};
    const SDL_GPUBufferRegion region{one.buffer.get(), 0, static_cast<std::uint32_t>(first.size() + then.size())};
    SDL_UploadToGPUBuffer(pass, &from, &region, true);
}

void Lamps::send(SDL_GPUCommandBuffer* buffer, const Camera& camera, std::span<const float> marks, const std::optional<Place>& around) {
    shadowed_ = near_ = 0;
    if (lamps_.empty()) {
        return;  // FrameUniform::shown says so, and nobody looks
    }
    const Timed timed("lamps");
    plain_.clear();
    const auto tell = [&](const Lamp& lamp, float mark) {
        seen_.push_back(four(lamp.at - camera.eye, lamp.reach));
        seen_.push_back(four(lamp.light, mark));
    };
    seen_.clear();
    for (std::size_t i = 0; i < lamps_.size(); ++i) {
        if (marks[i] == 0) {
            plain_.push_back(lamps_[i]);
            tell(lamps_[i], 0);
        }
    }
    for (std::size_t i = 0; i < lamps_.size(); ++i) {
        if (marks[i] != 0) {
            tell(lamps_[i], marks[i]);
            ++shadowed_;
        }
    }
    grid_.fill(camera, plain_);
    numbers_.assign(grid_.lists().begin(), grid_.lists().end());
    if (around) {  // the nearest ones are kept in order while all go by
        const Vec3 there = *around - camera.eye;
        std::array<std::pair<float, std::uint32_t>, kNear> nearest;
        for (std::uint32_t i = 0; i < lamps_.size(); ++i) {
            const std::array<float, 4>& where = seen_[std::size_t{2} * i];
            const Vec3 way = Vec3{where[0], where[1], where[2]} - there;
            const std::pair one{dot(way, way), i};
            if (near_ == kNear && one >= nearest.back()) {
                continue;
            }
            near_ = std::min(near_ + 1, kNear);
            const auto last = nearest.begin() + static_cast<std::ptrdiff_t>(near_) - 1, place = std::upper_bound(nearest.begin(), last, one);
            std::move_backward(place, last, last + 1);
            *place = one;
        }
        std::ranges::transform(std::span(nearest).first(near_), std::back_inserter(numbers_), &std::pair<float, std::uint32_t>::second);
    }
    const std::span<const std::byte> boxes = std::as_bytes(std::span(grid_.boxes())), numbers = std::as_bytes(std::span(numbers_)), places = std::as_bytes(std::span(seen_));
    make_room(lists_, boxes.size() + numbers.size());
    make_room(places_, places.size());
    const CopyPass pass(buffer, "send lamps");
    put(pass.get(), lists_, boxes, numbers);
    put(pass.get(), places_, places, {});
}

void Lamps::bind(SDL_GPURenderPass* pass) const {
    const std::array<SDL_GPUBuffer*, 2> read{lists_.buffer.get(), places_.buffer.get()};
    SDL_BindGPUFragmentStorageBuffers(pass, 0, read.data(), 2);
}

std::uint64_t Lamps::content() const {
    std::uint64_t sum = lamps_.size();
    for (const Lamp& lamp : lamps_) {
        const std::array<double, 8> all{lamp.at.x, lamp.at.y, lamp.at.z, static_cast<double>(lamp.light.x), static_cast<double>(lamp.light.y), static_cast<double>(lamp.light.z), static_cast<double>(lamp.reach),
                                       lamp.shadows ? static_cast<double>(lamp.body) : -1.0};
        sum = mixed_bytes(sum, std::as_bytes(std::span(all)));
    }
    return sum;
}

}  // namespace engine

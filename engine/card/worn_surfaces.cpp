#include "engine/card/worn_surfaces.hpp"

#include <algorithm>
#include <bit>
#include <cstring>

#include "engine/card/named.hpp"

namespace engine {

namespace {

static_assert(sizeof(Surface) == 48);  // as Surface in shaders/shape.glsl

template <typename One>
bool put(std::vector<One>& all, std::uint32_t number, const One& to) {  // false if it is there already
    if (number < all.size() && std::ranges::equal(std::as_bytes(std::span(&all[number], 1)), std::as_bytes(std::span(&to, 1)))) {
        return false;
    }
    all.resize(std::max<std::size_t>(all.size(), number + std::size_t{1}));
    all[number] = to;
    return true;
}

}  // namespace

void ListOnCard::send(SDL_GPUCommandBuffer* buffer, std::span<const std::byte> all) {
    sending_ = sent_;
    if (sent_ || all.empty()) {
        return;
    }
    if (all.size() > room_) {
        constexpr std::size_t kLeast = 4096;
        const std::size_t more = std::bit_ceil(std::max(all.size(), kLeast));
        room_ = 0;  // until there are both: the card may refuse one, and the next picture must not count on it
        buffer_ = make_buffer(device_, name_, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, static_cast<std::uint32_t>(more));
        way_ = make_transfer(device_, name_, SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, static_cast<std::uint32_t>(more));
        room_ = more;
    }
    // `true`: other memory, should the card still be fetching those of the last picture.
    std::memcpy(check(SDL_MapGPUTransferBuffer(device_, way_.get(), true), "the way to the graphics card"), all.data(), all.size());
    SDL_UnmapGPUTransferBuffer(device_, way_.get());
    const CopyPass pass(buffer, "send what shapes are made of");
    const SDL_GPUTransferBufferLocation from{way_.get(), 0};
    const SDL_GPUBufferRegion to{buffer_.get(), 0, static_cast<std::uint32_t>(all.size())};
    SDL_UploadToGPUBuffer(pass.get(), &from, &to, true);
    sending_ = true;
}

void WornSurfaces::begin(std::size_t most) {
    all_.clear();
    all_.reserve(most);
    surfaces_.changed();
}

bool WornSurfaces::change(std::uint32_t number, const Surface& to, const WornMaps* maps) {
    bool changed = false;
    if (put(all_, number, to)) {
        surfaces_.changed();
        changed = true;
    }
    if (maps != nullptr && put(maps_, number, *maps)) {
        all_maps_.changed();
        changed = true;
    }
    return changed;
}

void WornSurfaces::send(SDL_GPUCommandBuffer* buffer) {
    surfaces_.send(buffer, std::as_bytes(std::span(all_)));
    all_maps_.send(buffer, std::as_bytes(std::span(maps_)));
}

void WornSurfaces::handed_in() {
    surfaces_.handed_in();
    all_maps_.handed_in();
}

}  // namespace engine

#include "engine/card/old_places.hpp"

#include <algorithm>
#include <bit>
#include <cstring>

#include "engine/card/painter_parts.hpp"

namespace engine {

void OldPlaces::begin(bool before) {
    now_.seen.clear();
    now_.placements.clear();
    thens_.clear();
    known_ = begun_ = 0;
    if (!before) {
        before_.seen.clear();
        before_.placements.clear();
    }
}

void OldPlaces::add(std::uint64_t who, std::uint32_t kind, std::span<const Placement> now) {
    if (who == 0) {
        thens_.resize(thens_.size() + now.size(), Placement{{}});
        return;
    }
    const Seen seen{who, kind, static_cast<std::uint32_t>(now_.placements.size()), static_cast<std::uint32_t>(now.size())};
    now_.seen.push_back(seen);
    now_.placements.insert(now_.placements.end(), now.begin(), now.end());
    const auto same = std::ranges::lower_bound(before_.seen, seen.key(), {}, &Seen::key);
    if (same != before_.seen.end() && same->key() == seen.key() && same->parts == seen.parts) {
        const auto first = before_.placements.begin() + same->first;
        thens_.insert(thens_.end(), first, first + same->parts);
        ++known_;
    } else {
        thens_.resize(thens_.size() + now.size(), Placement{{}});
        ++begun_;
    }
}

void OldPlaces::send(SDL_GPUCommandBuffer* buffer) {
    if (thens_.empty()) {
        return;
    }
    if (thens_.size() > room_) {
        const std::size_t more = std::bit_ceil(std::max<std::size_t>(thens_.size(), 256));
        const auto bytes = static_cast<std::uint32_t>(more * sizeof(Placement));
        room_ = 0;  // until there are both: the card may refuse one, and the next picture must not count on it
        buffer_ = make_buffer(device_, "where models were", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, bytes);
        way_ = make_transfer(device_, "where models were, on its way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, bytes);
        room_ = more;
    }
    const auto bytes = static_cast<std::uint32_t>(thens_.size() * sizeof(Placement));
    // `true`: other memory, should the card still be fetching those of the last picture.
    std::memcpy(check(SDL_MapGPUTransferBuffer(device_, way_.get(), true), "the way to the graphics card"), thens_.data(), bytes);
    SDL_UnmapGPUTransferBuffer(device_, way_.get());
    const CopyPass pass(buffer, "send where models were");
    const SDL_GPUTransferBufferLocation from{way_.get(), 0};
    const SDL_GPUBufferRegion to{buffer_.get(), 0, bytes};
    SDL_UploadToGPUBuffer(pass.get(), &from, &to, true);
}

void OldPlaces::handed_in() {
    std::swap(now_, before_);
    std::ranges::sort(before_.seen, {}, &Seen::key);
}

}  // namespace engine

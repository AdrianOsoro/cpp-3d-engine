#include "engine/render/surface_book.hpp"

#include <algorithm>
#include <bit>

namespace engine {

SurfaceBook::SurfaceBook(Renderer& renderer, std::uint64_t lately) : renderer_(renderer), lately_(std::max<std::uint64_t>(lately, 1)) {}

SurfaceBook::~SurfaceBook() {
    for (const auto& [numbers, entry] : entries_) {
        renderer_.forget(entry.material);
    }
}

std::size_t SurfaceBook::HashNumbers::operator()(const Numbers& numbers) const {
    std::uint64_t sum = 0;
    for (const std::uint32_t number : numbers) {
        sum = (std::rotl(sum, 5) ^ number) * 0x9E3779B97F4A7C15ULL;  // 2^64 over the golden ratio: spreads what differs in a few bits over all of them
    }
    return static_cast<std::size_t>(sum ^ sum >> 32);
}

MaterialId SurfaceBook::of(const Surface& surface) {
    const auto [place, is_new] = entries_.try_emplace(std::bit_cast<Numbers>(surface));
    if (is_new) {  // the place first: if there is no memory for that, the renderer has nothing that nobody would ever forget
        try {
            place->second.material = renderer_.keep(SurfaceMaterial{.surface = surface});
        } catch (...) {
            entries_.erase(place);
            throw;
        }
    }
    place->second.asked = picture_;
    return place->second.material;
}

void SurfaceBook::next_picture() {
    ++picture_;
    const auto is_old = [&](const auto& one) { return picture_ - one.second.asked > lately_; };
    going_.clear();
    for (const auto& one : entries_) {
        if (is_old(one)) {
            going_.push_back(one.second.material);
        }
    }
    if (going_.empty()) {
        return;
    }
    std::erase_if(entries_, is_old);
    std::ranges::sort(going_);  // in the same order on every computer, for the next ones get their numbers
    for (const MaterialId material : going_) {
        renderer_.forget(material);
    }
}

}  // namespace engine

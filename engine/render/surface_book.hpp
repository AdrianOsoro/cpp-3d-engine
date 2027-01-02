// Materials for things that say themselves what they look like: from a Surface to its MaterialId. Each is kept once, however many things look like that, and
// forgotten when nobody has asked for it lately. So a thing that changes its colour in every picture does not fill the renderer.
//
//   SurfaceBook book(renderer);
//   ... for each picture:
//   book.next_picture();
//   snapshot.add({.at = crate.at, .mesh = box, .material = book.of(crate.surface)});
//
// What has pictures on it is described by a SurfaceMaterial, and whoever keeps the pictures keeps that too.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "engine/render/renderer.hpp"

namespace engine {

class SurfaceBook {
public:
    static constexpr std::uint64_t kLately = 120;  // pictures: two seconds, so what blinks is not made anew each time

    // The renderer has to outlive it. `lately`: after so many pictures without being asked for a material is forgotten. A picture that is drawn later than
    // that after it was filled would show plain white instead; at 1 that is the picture after the next.
    explicit SurfaceBook(Renderer& renderer, std::uint64_t lately = kLately);
    ~SurfaceBook();  // forgets them all
    SurfaceBook(const SurfaceBook&) = delete;
    SurfaceBook& operator=(const SurfaceBook&) = delete;

    // Ask for each picture anew, and do not remember the answer: that is how the book knows that it is still worn. One thread at a time: who fills a snapshot
    // from several (Snapshot::add_block()) asks for all materials before that, and the threads only read the answers. Throws what
    // Renderer::keep() throws, for a surface that is none or if there is no room; then nothing is kept.
    MaterialId of(const Surface& surface);
    void next_picture();  // once for each snapshot, however many views look at it
    std::size_t size() const { return entries_.size(); }

private:
    using Numbers = std::array<std::uint32_t, sizeof(Surface) / sizeof(std::uint32_t)>;  // the same to the last bit
    struct HashNumbers {
        std::size_t operator()(const Numbers& numbers) const;
    };
    struct Entry {
        MaterialId material{};
        std::uint64_t asked = 0;  // in which picture, the last time
    };

    Renderer& renderer_;
    std::uint64_t lately_, picture_ = 0;
    std::unordered_map<Numbers, Entry, HashNumbers> entries_;
    std::vector<MaterialId> going_;  // of next_picture() alone, for its memory
};

}  // namespace engine

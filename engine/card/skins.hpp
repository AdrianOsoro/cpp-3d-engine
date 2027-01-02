// Shapes that bend with bones. The card moves their corners once for each picture, before anything is drawn; from then on each such thing is a shape of its
// own that begins somewhere in one large buffer. So shadows, depths and what smooths edges over time take it like any other.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "engine/card/named.hpp"
#include "engine/card/painter_parts.hpp"
#include "engine/view/shape.hpp"

namespace engine {

struct SkinProgram {
    explicit SkinProgram(SDL_GPUDevice* device);
    CardComputer bends;
};

class Skins {  // of one view
public:
    struct Kept {  // beside the corners of a shape: how they follow the bones
        CardBuffer corners;
        std::vector<Caster> around;  // for each bone the ball round all corners that follow it, as they were modelled
    };
    explicit Skins(SDL_GPUDevice* device) : device_(device) {}

    static Kept keep(SDL_GPUDevice* device, const Shape& shape);  // throws std::invalid_argument if the shape has more corners than can be moved
    // The ball round a thing whose bones are so.
    static Caster around(const Kept& kept, std::span<const Placement> bones);

    // For each picture, in this order. `before`: as for OldPlaces.
    void begin(bool before);
    // Things of one shape. `bones`: those of the first, then those of the next; what moves each from how it was modelled. `who`: each thing's number, or
    // nothing. Returns where the corners of the first will begin; those of the next follow. Nothing if there is no room for them any more: the log tells it once.
    // `parts`: as in ShapeRun, or none.
    std::optional<std::uint32_t> add(const Kept& kept, SDL_GPUBuffer* corners, std::uint32_t many, std::span<const Placement> bones, std::size_t things, std::span<const std::uint64_t> who, std::span<const std::uint32_t> parts, std::uint32_t shape);
    void send(SDL_GPUCommandBuffer* buffer, const SkinProgram& program);
    void handed_in();

    SDL_GPUBuffer* now() const { return bent_[at_].get(); }  // ShapeCorners
    SDL_GPUBuffer* before() const { return bent_[1 - at_].get(); }
    struct Was {
        bool again = false;  // in now(), and not in before()
        std::uint32_t first = 0;
    };
    // Where its corners of the picture before begin, if it was there. If it had another shape then, those of this shape are moved once more, as its bones
    // were: so a person with fewer triangles walks on. Nothing if there were fewer bones than this shape follows. `kind`: its part, or its shape. Before send().
    std::optional<Was> was(const Kept& kept, SDL_GPUBuffer* corners, std::uint32_t many, std::uint64_t who, std::uint32_t kind, std::uint32_t shape);
    std::size_t corners() const { return corners_; }                              // moved for this picture

private:
    struct Job {
        SDL_GPUBuffer *corners, *skin;
        std::uint32_t things;
        std::array<std::uint32_t, 4> numbers;  // as in skin.comp
    };
    struct Seen {
        std::uint64_t who = 0;
        std::uint32_t kind = 0, first = 0;
        std::uint32_t shape = 0, bones = 0, each = 0;  // which bones it had: so many, from there on
        auto key() const { return std::pair(who, kind); }
    };
    SDL_GPUDevice* device_;
    std::vector<Job> jobs_;
    std::vector<Placement> bones_, bones_before_;
    bool told_ = false;                     // that there is no room
    std::vector<Seen> seen_, seen_before_;  // the second by key()
    std::array<CardBuffer, 2> bent_;
    std::array<std::size_t, 2> room_{};
    std::size_t at_ = 0, corners_ = 0;
    CardBuffer bones_there_;
    CardTransfer way_;
    std::size_t bones_room_ = 0;
};

}  // namespace engine

// Where models and shapes lay in the picture before, for edges that are smoothed over time: see shaders/moved.glsl.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "engine/base/rotation.hpp"
#include "engine/card/named.hpp"
#include "engine/card/parts.hpp"

namespace engine {

class OldPlaces {
public:
    explicit OldPlaces(SDL_GPUDevice* device) : device_(device) {}

    // For each picture, in this order. `before`: what was handed in last has to do with this picture. What is kept counts only once the
    // card has taken the work, as in TimeSmoother.
    void begin(bool before);
    // `now`: its parts, counted from the eye. `who`: 0 if nobody says. `kind`: its model, for one number may stand for a thing of each; or its part, see ShapeRun.
    void add(std::uint64_t who, std::uint32_t kind, std::span<const Placement> now);
    void send(SDL_GPUCommandBuffer* buffer);
    void handed_in();

    // As many as were added, each counted from the eye of the picture before; all 0 where nobody knows.
    SDL_GPUBuffer* buffer() const { return buffer_.get(); }
    std::size_t known() const { return known_; }  // things of this picture that were in the one before
    std::size_t begun() const { return begun_; }  // and those that say who they are, but were not

private:
    struct Seen {
        std::uint64_t who = 0;
        std::uint32_t kind = 0, first = 0, parts = 0;
        auto key() const { return std::pair(who, kind); }
    };
    struct Picture {
        std::vector<Seen> seen;
        std::vector<Placement> placements;
    };
    const Seen* find(const Seen& wanted);  // in before_
    SDL_GPUDevice* device_;
    Picture now_, before_;
    // Nearly always things come in the same order as in the picture before. So the one after the last that was found is asked first, and only when that is
    // another one is anything sorted.
    std::size_t next_ = 0;
    std::vector<Seen> sorted_;  // before_.seen by key(); empty until somebody wants it
    std::vector<Placement> thens_;
    CardBuffer buffer_;
    CardTransfer way_;
    std::size_t room_ = 0, known_ = 0, begun_ = 0;
};

}  // namespace engine

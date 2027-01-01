// Takes one corner after another out of joined shapes, always the one that is missed least, until nothing is left to take or the caller has enough. What was
// done is written down, so the triangles can be had as they were after any number of steps. simpler.hpp is for users.
#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

#include "engine/render/joined.hpp"

namespace engine {

struct Collapses {
    static constexpr std::uint32_t kNever = UINT32_MAX;
    static constexpr double kRounding = 1e-28;  // the square of a distance, in parts of JoinedShapes::size, that is none: so much comes of counting in doubles, and a float holds a place a million times worse
    struct Step {
        double cost = 0;              // about the square of how far the surface moved, in parts of JoinedShapes::size
        std::uint32_t triangles = 0;  // that are left after it
    };
    std::vector<Step> steps;
    // What follows is "since step n" or kNever: it counts once more than n steps are done.
    std::vector<std::uint32_t> gone_since;     // of each triangle
    std::vector<std::uint32_t> becomes;        // of each corner: another one takes its place ...
    std::vector<std::uint32_t> becomes_since;  // ... since then
    std::vector<std::uint32_t> piece_since;    // of each piece: since when it is left out as a whole, being too small to be seen

    // The corners of the triangles that are left after so many steps, and which triangles those are.
    void after(const JoinedShapes& of, std::size_t steps_done, std::vector<std::uint32_t>& corners, std::vector<std::uint32_t>& which) const;
};

struct CollapseLimits {
    std::size_t triangles = 0;                                    // it stops as soon as there are no more
    double cost = std::numeric_limits<double>::infinity();        // and before a step that costs more
    bool borders_stay = false;
    std::vector<double> shines{};                                 // as in SimplerRules, of each shape; or none of any
};
Collapses collapse(std::span<const Shape* const> shapes, const JoinedShapes& all, const CollapseLimits& limits);

}  // namespace engine

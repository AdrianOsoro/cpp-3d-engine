// Where someone with legs gets to from a cell with one step: to its eight neighbours, over an edge, up a jump, down a fall, through shallow water.
// Each step is tried with the same sweeps with which bodies move (physics/bodies.hpp). So stairs, slabs, fences, panes and low ceilings need no rules
// of their own, and what is found here can really be walked.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include "engine/physics/bodies.hpp"

namespace engine {

struct Legs {
    std::int32_t half_width = grains_of(0.3), height = grains_of(1.8);
    std::int32_t step = grains_of(9.0 / 16);      // what it walks over: kStepHeight of the walkers
    std::int32_t jump = grains_of(1.25);          // a little less than it can, or it would not get over the edge
    std::int32_t farthest_fall = grains_of(3);
    float deepest = 0.6F;                         // the share of it that may be under water: with more it would float
    // What it dislikes, in metres that it would rather walk round.
    float jump_costs = 1, fall_costs = 0.5F, wade_costs = 1;  // each jump; each metre of falling; each metre in water
    friend bool operator==(const Legs&, const Legs&) = default;
};

enum class StepKind : std::uint8_t { walk, jump, fall };

// In the middle of a cell, with the feet so high.
struct Standing {
    std::int32_t x = 0, z = 0;
    std::int32_t feet = 0;  // grains, up to 32 km from zero
    friend bool operator==(const Standing&, const Standing&) = default;
};
struct StandingHash {
    std::uint64_t operator()(const Standing& at) const {
        std::uint64_t all = (std::uint64_t{static_cast<std::uint32_t>(at.x)} << 32 | static_cast<std::uint32_t>(at.z)) * 0x9e3779b97f4a7c15;
        all = (all ^ all >> 29 ^ static_cast<std::uint32_t>(at.feet)) * 0xbf58476d1ce4e5b9;
        return all ^ all >> 32;
    }
};
Place place_of(const Standing& at);
Standing cell_of(Place feet);  // whether anybody can stand there or not
// What a way from one to the other costs at least, if nothing is in the way: straight across the squares, then along them.
float least_between(const Standing& a, const Standing& b);

class CellSteps {
public:
    CellSteps(Ground& ground, const Legs& legs) : ground_(ground), legs_(legs) {}

    struct Step {
        Standing to;
        float costs = 0;
        StepKind how = StepKind::walk;
    };
    // Valid until the next call.
    std::span<const Step> from(const Standing& at);
    // Who is at this place stands here, or in the cell next to it that has room. Nothing if they are in the air, in a wall or in deep water.
    std::optional<Standing> standing(Place feet);
    // Whether one can walk from here to there in a straight line, on dry ground, without a jump or a fall. `spare`: with so much room
    // more at each side, for those who do not keep to the line exactly.
    bool straight(Place from, Place to, std::int32_t spare = 0);

private:
    std::optional<std::int32_t> walk(const Standing& at, int along, int by);
    Grains move(Span3& body, int axis, Grains by);
    std::optional<Step> one(const Standing& at, int along, int by);
    std::optional<Step> across(const Standing& at, int by_x, int by_z);
    std::optional<Standing> settle(const Standing& above, std::int32_t farthest);
    bool finish(const Standing& from, Step& step);
    Span3 box(const Standing& at) const;

    Ground& ground_;
    Legs legs_;
    std::array<Step, 8> steps_{};
};

}  // namespace engine

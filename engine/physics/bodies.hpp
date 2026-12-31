// Upright boxes that move among cells: people, animals, things that fall. A body never enters a solid cell: each move is a
// sweep along one axis at a time, through every cell on the way, so nothing is too fast to be stopped. Bodies know
// nothing of each other: whoever has several gives each the room that is its own for a step (see engine/creatures).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/base/maths.hpp"
#include "engine/physics/solids.hpp"
#include "engine/voxel/cell_map.hpp"

namespace engine {

using Spot = std::array<Grains, 3>;  // x, y, z in grains

Spot spot_of(Place place);
Place place_of(const Spot& spot);
constexpr std::int32_t grains_of(double metres) { return static_cast<std::int32_t>(metres * static_cast<double>(kGrains) + (metres < 0 ? -0.5 : 0.5)); }

struct Span3 {
    Spot low, high;
    void shift(int axis, Grains by) {
        low[static_cast<std::size_t>(axis)] += by;
        high[static_cast<std::size_t>(axis)] += by;
    }
    bool holds(const Span3& other) const {
        for (std::size_t i = 0; i < 3; ++i) {
            if (other.low[i] < low[i] || other.high[i] > high[i]) {
                return false;
            }
        }
        return true;
    }
};

// The world as bodies feel it. One for each thread, because the reader remembers where it was.
struct Ground {
    Ground(const CellMap& map, const SolidTable& table) : cells(map), solids(&table) {}
    CellReader cells;
    const SolidTable* solids;
    // As cells.at(), for whoever asks for the same few cells again and again, as a body does from all sides in each step: the
    // last ones are kept, and not looked for in their packed section every time.
    CellId at(Int3 cell) {
        Kept& kept = kept_[static_cast<std::size_t>((cell.x & 3) | (cell.z & 3) << 2 | (cell.y & 7) << 4)];
        if (!kept.filled || kept.cell != cell) {
            kept = {cell, cells.at(cell), true};
        }
        return kept.id;
    }
    // Where the body that is stepped next has to stay, as if there were walls round it. Nothing: wherever it likes.
    std::optional<Span3> room;

private:
    struct Kept {
        Int3 cell;
        CellId id = kEmpty;
        bool filled = false;
    };
    std::array<Kept, 128> kept_{};  // 4 x 8 x 4 cells next to each other never push one another out
};

bool is_free(Ground& ground, const Span3& box);
// The solid boxes that a box lies against, on any of its sides, without being in them. For looking, not for play.
void touched_by(Ground& ground, const Span3& box, std::vector<Span3>& out);
// How far the box gets along an axis before something solid stops it: `distance` or less, with the same sign. The box must be
// free where it starts.
Grains sweep(Ground& ground, const Span3& box, int axis, Grains distance);

// What a body found out about the cells round it, so that it need not ask again in every step: someone who walks is in the
// same cells for half a second. It holds until the map has another revision, and only saves time: without it all goes the same.
struct Around {
    std::uint64_t revision = 0;  // of the map; 0 if it knows nothing
    Span3 open{};    // nothing solid, no water, no ladder
    Span3 floor{};   // a solid box whose top is the lower side of `open`
};

struct Body {
    Spot at{};      // the middle of its underside
    Vec3 velocity;  // metres a second
    std::int32_t half_width = grains_of(0.3), height = grains_of(1.8);
    std::int32_t step = 0;    // how high an edge it steps up, and down without falling
    float weight = 1;         // the share of gravity and lift it feels; 0 for someone who flies or climbs
    bool steered = false;     // its owner sets how fast it goes sideways, so nothing slows it
    bool keeps_to_edges = false;  // on the ground, it goes nowhere where it would fall

    // How the last step ended.
    bool on_ground = false;
    bool blocked = false;     // something stopped it sideways
    bool in_a_wall = false;   // something solid came where it stands; it is being let out
    std::int32_t stepped = 0;  // how far it was lifted, or set down, by an edge

    Around around;

    Span3 box() const {
        return {{at[0] - half_width, at[1], at[2] - half_width}, {at[0] + half_width, at[1] + height, at[2] + half_width}};
    }
};

struct Nature {
    float gravity = 20;      // twice the true one: with the true one, jumps in games feel like those on the moon
    float fastest = 100;     // metres a second in any direction
    float fastest_fall = 60;
    float floats_at = 0.85F;     // the share of a body that is under water when water carries it
    float water_drag = 2.5F;     // the share of its speed a body loses in a second, about; as is the next
    float ground_drag = 8;
    float way_out = 3;           // metres a second, for a body that a wall was put on
};

// What a body is in, besides air.
struct Surroundings {
    float under_water = 0;  // 0..1
    bool at_ladder = false;
};
Surroundings look_round(Ground& ground, const Body& body);

// One step: weight, water, then the way it goes.
void step_body(Ground& ground, Body& body, const Surroundings& around, const Nature& nature, float seconds);

// All at once on all threads, with the same result on any number of them.
void step_bodies(Jobs& jobs, const CellMap& map, const SolidTable& solids, std::span<Body> bodies, const Nature& nature, float seconds);

// Bodies are handed to the threads in groups: one alone is too little work for a job.
inline constexpr std::size_t kBodiesInAJob = 64;

}  // namespace engine

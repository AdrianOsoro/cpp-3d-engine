// Water that flows over ground: rivers, puddles that run together, a broken dam, waves that a raft makes and that lift another. Seen from above it is a
// grid of columns, and each has one height and one speed from top to bottom ("shallow water"). So it knows no breakers and no water under water; a flat
// lake is cheaper as a Pool, and the sea is view/waves.hpp.
//
//   ShallowWater river({.corner = {-16, 0, -16}, .wide = 128, .deep = 128, .cell = 0.25f}, ground);
//   river.fill(0.4f);
//   river.act(world, kStep);   // before each step: what floats is carried, and takes its place in the water
//   world.step(kStep, &jobs);
//   river.step(kStep, &jobs);
//
// Heights are whole numbers of a quarter of a micrometre. What leaves one column arrives in the next to the last unit, so no water is ever lost or made,
// and a lake lies exactly still. The flow is kept on the sides between the columns. What it carries along is reckoned so that the push of the water is kept
// (after Stelling and Duinmeijer, "A staggered conservative scheme for every Froude number in rapidly varied shallow water flows", 2003): that alone
// makes the front of a flood run as fast as it should. No column gives more than it has (the idea of "virtual pipes").
// Only + - * / and roots are used, so it is the same on every computer, and on any number of threads.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/rigid/effects/pool.hpp"
#include "engine/rigid/world/world.hpp"

namespace engine::rigid {

struct ShallowSetup {
    Place corner{};              // where x and z are least; the heights of the ground count from its y
    int wide = 128, deep = 128;  // columns along x and along z. All round stands a wall
    float cell = 0.25f;          // metres, the edge of a column
    float gravity = 9.81f;
    float density = 1000;        // kg a cubic metre
    float rub = 0.003f;          // how the ground slows the water: 0.002 smooth concrete, 0.01 stones, 0 not at all
};

class ShallowWater {
public:
    static constexpr float kHighest = 120;  // metres: nothing may be farther above or below the corner

    // `ground`: wide x deep heights, x first. Dry at first. Throws std::invalid_argument if a number does not fit.
    ShallowWater(const ShallowSetup& setup, std::span<const float> ground);
    const ShallowSetup& setup() const { return setup_; }

    void fill(float level);                     // from the corner's y: each column that is lower gets water up to there
    void set_depth(int x, int z, float depth);  // metres
    void set_ground(int x, int z, float height);  // the water on it stays and is lifted or sinks: a dam breaks, a sluice opens
    void push(int x, int z, Vec3 faster);       // metres a second, for the water of this column

    // What floats or lies in the water: pushes it, and notes how much water each takes the place of. Before World::step(), with the same seconds.
    void act(World& world, float seconds);
    std::span<const Wet> wet() const { return wet_; }  // who was awake and in the water at the last act()
    void step(float seconds, Jobs* jobs = nullptr);
    int parts() const { return parts_; }  // into how many the last step was cut: waves may not run over more than about half a column in each

    float ground(int x, int z) const { return metres(ground_[at(x, z)]); }
    float depth(int x, int z) const { return metres(depth_[at(x, z)]); }
    float level(int x, int z) const { return metres(level_of(at(x, z))); }  // of the surface, also where a body lies in it
    Vec3 flow(int x, int z) const;                                          // metres a second
    double volume() const;                                                  // cubic metres, exactly

private:
    using Units = std::int32_t;
    static constexpr float kUnits = 4194304;             // to a metre
    static constexpr Units kWall = Units{1} << 30;
    static constexpr int kRows = 16;                     // that a thread takes at once
    static float metres(Units u) { return static_cast<float>(u) / kUnits; }
    std::size_t at(int x, int z) const { return static_cast<std::size_t>(z + 1) * line_ + static_cast<std::size_t>(x + 1); }
    Units level_of(std::size_t i) const { return ground_[i] + depth_[i] + lifted_[i]; }

    // One part of a step, row by row. Each of these writes only its own row, and reads what the one before has written everywhere.
    void want(int z, float by);
    void share(int z);
    void send(int z);
    void arrive(int z);
    void speed_up(int z, float seconds);
    float fastest(int z) const;

    // Bodies in it: shallow_bodies.cpp.
    struct Window {  // columns, both ends included
        int west, north, east, south;
    };
    struct Around {  // the water round a body, as a plane through the body's middle
        bool any = false;
        float level = 0;  // from the corner's y
        Vec3 normal{0, 1, 0}, flow;
    };
    Window window(const Standing& body, Vec3 wide, int more) const;
    Around look_around(const Standing& body, Vec3 wide) const;
    void take_place(const Standing& body, float seconds);
    struct Lying;
    void act_on(World& world, const Lying& lies, float seconds);

    ShallowSetup setup_;
    std::size_t line_ = 0;                               // columns from one row to the next: a wall on each side
    std::vector<Units> ground_, depth_, lifted_, level_;  // lifted: by what lies in it
    std::vector<float> east_, south_, east_next_, south_next_;  // speed through the side to the next column
    std::vector<float> wants_east_, wants_south_, gives_;
    std::vector<Units> goes_east_, goes_south_;
    std::vector<float> row_fastest_;
    int parts_ = 1;

    struct Covered {
        int x, z;
        float lifts;      // metres by which the body lifts the surface there
        float deep, out;  // metres of it under water, in the mean; over how much of the column it comes out of the water
    };
    struct Lying {  // a body in the water, during act()
        Standing body;
        Around now, slow;  // the water round it, and the plane that says how much it displaces, which follows slowly
        Under part;
        Vec3 wide;
        std::size_t first, last;  // of its columns in covered_
    };
    struct Before {  // by the body's slot
        std::uint32_t round = 0;
        std::uint64_t act = 0;
        float level = 0;        // the plane by which it displaced water at the last act()
        Vec3 normal;
        float awake_level = 0;  // the water round it when it was last awake
        Vec3 awake_flow;
    };
    std::uint64_t acts_ = 0;
    std::vector<Covered> covered_;             // of all bodies, one after another
    std::vector<Lying> lying_;
    std::vector<Units> lifts_;                 // what becomes lifted_ when all have been asked
    std::vector<std::size_t> lifted_columns_;  // in which lifts_ is not 0; some more than once
    std::vector<Before> before_;
    std::vector<Standing> near_;
    std::vector<Wet> wet_;
};

}  // namespace engine::rigid

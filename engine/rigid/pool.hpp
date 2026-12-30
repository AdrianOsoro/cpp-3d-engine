// Water in which bodies float, sink and are carried off. It is only a region and a level: what it looks like is view/water.hpp, and neither needs
// blocks.
//
//   Pool lake({.low = {-20, -5, -20}, .high = {20, 0, 20}});
//   lake.act(world, kStep);   // before each step
//   world.step(kStep);
//
// Lift is Archimedes' law: as much as the water weighs that a body takes the place of, in the middle of the part that is under water. That
// part is cut out exactly, and so a plank lies flat, a log turns until it lies well, and a raft with a crate on one side leans.
// Whoever falls in sets water moving, and loses at once as much speed as that takes: that is the slap (von Karman, 1929). On the way out the
// water keeps it, so nothing is thrown back out as from a trampoline.
// Drag grows with the square of the speed, and a flat side has more of it than an edge. The surface itself stays flat.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "engine/rigid/world.hpp"

namespace engine::rigid {

struct PoolSetup {
    Place low, high;       // two corners of the region; high.y is the level of the water
    float density = 1000;  // kg a cubic metre: 1025 for the sea, 900 for oil
    Vec3 flow{};           // metres a second, of a river
    float drag = 1;        // times that of water
    float gravity = 9.81f; // as the world's Rules have it
};

struct Wet {
    BodyId body;
    float under = 0;     // 0 to 1: how much of it
    Vec3 past;           // how fast it goes through the water there, metres a second: for splashes and sounds
};

// The part of a solid below a level surface that lies `level` above its middle.
struct Under {
    float volume = 0;  // cubic metres
    Vec3 middle;       // of that part, from the solid's
};
Under under(const Solid& solid, Quat turn, float level);
float volume(const Solid& solid);

class Pool {
public:
    explicit Pool(const PoolSetup& setup) : setup_(setup) {}
    const PoolSetup& setup() const { return setup_; }
    void change(const PoolSetup& setup) { setup_ = setup, changed_ = true; }  // what sleeps in it wakes: the tide comes in, a sluice opens

    // Before each step, with the same seconds.
    void act(World& world, float seconds);
    std::span<const Wet> wet() const { return wet_; }  // who was awake and in the water at the last act(), in the order of the bodies

private:
    void act_on(World& world, const Standing& body, float seconds);
    float taken_along(BodyId body, float along);  // how many kilos of `along` were not yet moving with it at the last act()

    struct Before {  // by the body's slot: what it dragged along at the last act()
        std::uint32_t round = 0;
        std::uint64_t act = 0;
        float along = 0;
    };

    PoolSetup setup_;
    std::vector<Before> before_;
    std::uint64_t acts_ = 0;
    bool changed_ = false;
    std::vector<Standing> near_;
    std::vector<Wet> wet_;
};

}  // namespace engine::rigid

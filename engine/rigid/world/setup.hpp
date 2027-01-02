// What one gives to a world of bodies, and what it gives back to who asks: see world.hpp.
#pragma once

#include <cstdint>
#include <memory>
#include <optional>

#include "engine/base/rotation.hpp"
#include "engine/rigid/shapes/ground.hpp"
#include "engine/rigid/shapes/hull.hpp"
#include "engine/rigid/shapes/touch.hpp"
#include "engine/rigid/shapes/weight.hpp"
#include "engine/rigid/world/joint.hpp"

namespace engine::rigid {

struct Setup {
    Solid solid{};
    Transform where{};
    Vec3 velocity{};           // metres a second
    Vec3 spin{};               // radians a second, about the axis it points along
    float density = 500;       // kg a cubic metre, as wood; 0: it never moves, like ground
    float friction = 0.6f;     // of two bodies that touch, the geometric mean counts
    float bounce = 0;          // 0 to 1; of two, the greater
    std::uint32_t layers = 1;  // which kinds of thing it is, one bit each, as the game likes: for who asks only for some of them
    float rolling = 0.05f;     // what slows a rolling ball: like friction, but far less. As a football on grass; steel on steel has 0.001
    bool sleeps = true;        // false: it never falls asleep, nor does what it touches or is joined to
    std::shared_ptr<const Ground> ground{};  // then it is this, not `solid`, and never moves, whatever its density. Many may share one
    std::shared_ptr<const Hull> hull{};      // then it is this, not `solid`, and `where` is that of the hull's own middle and axes, see Hull::lies().
                                             // Bodies, balls, lines and walkers meet the true hull. Ground of triangles, water, blasts, and cloth with the corners
                                             // of what it lies on, take it for the box round it
    std::optional<OwnWeight> weight{};  // what it weighs, and then `density` does not count. Its place and its speed are still those of the middle of the solid
};

struct Rules {
    Vec3 gravity{0, -9.81f, 0};
    int parts = 4;             // each step is cut into so many; for what hangs together by joints into twice as many
    // For tests and measurements, not for games: nothing falls asleep, and the limits of report.hpp are lifted, whatever that costs. step() throws LimitHit
    // where one cannot be. The steps and their parts are as you ask for them, and the solver stays one of first order: finer steps come nearer to the truth.
    bool exact = false;
    bool sleep = true;         // what lies still sleeps, and costs nothing until something wakes it. World::report() says what that took away
    // How deep bodies may sink in, from what speed on they bounce and much else goes by the smaller one of the two that touch: each length times how thick that is,
    // in half metres from its middle to its nearest side, and each speed times the root of it. These are the ends of that: of a plate of 2 mm, and of what is 3 m thick:
    // what is thicker takes no softer spring than that, or ten blocks of 10 m sink into each other by 21 cm instead of 16.
    float finest = 0.002f, coarsest = 3;
};

struct Asking {  // whom a question to the world is about
    std::uint32_t layers = UINT32_MAX;  // only bodies that are in one of these
    BodyId but{};                       // and not this one, nor a limb of it
};

struct Met {
    BodyId body;
    float part = 1;  // of the way
    Place at;        // where they touch
    Vec3 out;        // the way that the body's surface faces there, of length 1
};

struct Meeting {  // of something that is no body itself, but asks what it would touch
    BodyId body;
    Vec3 away;        // from that body to the one who asks, length 1
    float gap = 0;    // below 0: that deep in each other
    Vec3 from_middle; // where: from the middle of the one who asks,
    Vec3 on_body;     // and from the body's
    Vec3 velocity;    // of the body there
};

struct Passing {  // a body that was near a place in the last step
    BodyId body;
    Solid solid;
    Transform where;  // now
    Vec3 moved;       // in that step
};

struct Standing {  // a body that is near a place now
    BodyId body;
    Solid solid;
    Transform where;
    const Ground* ground = nullptr;  // then it is this, for as long as the body is there
    float reach = 0;                 // from its middle to its farthest corner
    bool moves = false;              // it can
};

}  // namespace engine::rigid

// Who struck whom in the last step, and how hard: for sounds, sparks and dust. What only lies on something, slides or rolls is no knock.
#pragma once

#include <cstdint>
#include <vector>

#include "engine/rigid/world/world.hpp"

namespace engine::rigid {

struct Knock {
    BodyId a, b;      // of a whole: the limbs that met
    Place at;
    Vec3 away;        // from a to b, length 1
    float speed = 0;  // metres a second, with which they came together
    float back = 0;   // and with which they part again
    float push = 0;   // newton seconds, that stopped them and threw them back
    float joules() const { return push * speed / 2; }  // what was lost or given back in it
    float heavy() const { return push / (speed + back); }  // kilos: how much weight was behind it. A crate on the ground: its own, or less if it struck with a corner
};

// A fast body is braked in the step before it arrives, so that it ends at the surface and not in it. So a blow can be spread over two steps, and this
// remembers its first half: ask it after every step.
class Knocks {
public:
    // Those that came together faster than `from` and have now stopped or turned back, in the order of the contacts: at most one for each two bodies.
    // Valid until the next call.
    const std::vector<Knock>& find(const World& world, float from);

private:
    std::vector<Knock> done_, braked_, before_;
};

}  // namespace engine::rigid

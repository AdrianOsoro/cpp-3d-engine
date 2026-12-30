// Who struck whom in the last step, and how hard: for sounds, sparks and dust. What only lies on something, slides or rolls is no knock.
#pragma once

#include <cstdint>
#include <vector>

#include "engine/rigid/world.hpp"

namespace engine::rigid {

struct Knock {
    BodyId a, b;      // of a whole: the limbs that met
    Place at;
    Vec3 away;        // from a to b, length 1
    float speed = 0;  // metres a second, with which they came together
    float push = 0;   // newton seconds, that stopped them
    float joules() const { return push * speed / 2; }  // what was lost or given back in it
    float heavy() const { return push / speed; }       // kilos: how much weight was behind it. A crate on the ground: its own, or less if it struck with a corner
};

// Adds those that came together faster than `from`, in the order of the contacts: at most one for each two bodies.
void find_knocks(const World& world, float from, std::vector<Knock>& out);

}  // namespace engine::rigid

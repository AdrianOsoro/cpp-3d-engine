// What a solid weighs and how hard it is to turn, and the same of several that hold together.
#pragma once

#include <span>

#include "engine/base/rotation.hpp"
#include "engine/rigid/shapes/touch.hpp"

namespace engine::rigid {

struct Weight {
    float mass = 0;  // kg
    Vec3 heavy;      // inertia about its own three axes, kg m2
};
Weight weight_of(const Solid& solid, float density);

struct Heavy {  // one of several
    Weight weight;
    Local at;   // all as seen from the same place
};
struct Together {
    Weight weight;
    Local at;   // their common middle, turned so that the inertia has no mixed parts: about these three axes they spin without wobbling
};
// Throws std::invalid_argument if they weigh nothing.
Together together(std::span<const Heavy> parts);

}  // namespace engine::rigid

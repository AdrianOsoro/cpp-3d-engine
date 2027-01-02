// What a solid weighs and how hard it is to turn, and the same of several that hold together.
#pragma once

#include <array>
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

// What something weighs that is no even box, ball or capsule: a hammer, a loaded die, a car with its motor in front. As measured, or as a modelling program says.
struct OwnWeight {
    float mass = 0;                       // kg
    Vec3 middle;                          // of its weight, as seen from the middle of the solid and along its axes
    Mat3 inertia = scaling({0, 0, 0});    // kg m2, about that middle and along the same axes: [0][0] is the integral of y2 + z2, [0][1] that of -x y
};
// Throws std::invalid_argument, and says why, for what no thing can weigh: a number that is not finite, a weight or an inertia of 0 or less, a table that is not
// the same across its diagonal, or one main inertia larger than the two others together. A flat plate has just as much, so a 100,000th more passes as rounding.
Heavy checked(const OwnWeight& own);

using InertiaTable = std::array<std::array<double, 3>, 3>;
// Turned so that the table about the middle has no mixed parts.
Together along_own_axes(double mass, Vec3 middle, InertiaTable inertia);

}  // namespace engine::rigid

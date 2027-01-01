// From places in the world, which are doubles, to what the graphics card needs: floats, counted from the eye. The difference is taken in doubles, so
// what is near the eye is as exact 1,000 km from the middle of the world as in the middle.
#pragma once

#include <cstdint>
#include <span>

#include "engine/base/maths.hpp"
#include "engine/base/rotation.hpp"

namespace engine {

class Snapshot;

// So far from the middle, each way, a double still tells tenths of a millimetre apart. Farther away nothing can be shown.
inline constexpr double kFarthestPlace = 1e12;
constexpr bool is_in_reach(Place at) {  // false also for what is no number
    const auto within = [](double v) { return v >= -kFarthestPlace && v <= kFarthestPlace; };
    return within(at.x) && within(at.y) && within(at.z);
}

// As sized(placement({at, turn}, eye), size): first made so many times as large, then turned, then put there.
constexpr Placement from_eye(Place at, Quat turn, Vec3 size, Place eye) {
    Placement out = placement(Transform{at, turn}, eye);
    for (std::size_t row = 0; row < 12; row += 4) {
        out.m[row] *= size.x;
        out.m[row + 1] *= size.y;
        out.m[row + 2] *= size.z;
    }
    return out;
}
// Of these instances, in this order: a run of a DrawOrder, say, or all of it. `out` has as many places.
void from_eye(const Snapshot& snapshot, std::span<const std::uint32_t> instances, Place eye, std::span<Placement> out);

}  // namespace engine

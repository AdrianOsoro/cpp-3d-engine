// Where a capsule touches: a line with a skin all round it. Everything is asked of the line, and the skin taken off in the end.
#pragma once

#include "engine/rigid/shapes/touch.hpp"

namespace engine::rigid {

// As touch(). `a` is of any shape.
Touch touch_capsule(const Solid& a, Quat turn_a, const Solid& capsule, Quat turn, Vec3 offset, float reach, Fine fine = {});

struct Nearest {
    float on_first = 0, on_second = 0;  // -1..1: from one end to the other
    Vec3 between;                       // from the first line to the second
};
// Two lines, each given by its middle and half of it. `offset`: from the first middle to the second.
Nearest nearest_of_lines(Vec3 half_first, Vec3 half_second, Vec3 offset);

}  // namespace engine::rigid

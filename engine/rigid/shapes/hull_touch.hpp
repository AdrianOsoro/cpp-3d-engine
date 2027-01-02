// Where a hull touches: another one, a box, a ball or a capsule.
#pragma once

#include "engine/rigid/shapes/touch.hpp"

namespace engine::rigid {

// As touch(). `a` is of any shape, `hull` is a hull.
Touch touch_hull(const Solid& a, Quat turn_a, const Solid& hull, Quat turn, Vec3 offset, float reach, Fine fine = {}, LastSearch* known = nullptr);

// What a box needs to be asked as a hull is made when it is first wanted, and takes memory. Whoever must not ask for any within a step calls this before.
void ready_for_hulls();

// The two kinds of `a` that are round; see hull_near.cpp.
Touch touch_hull_ball(const Hull& hull, Quat turn, float radius, Vec3 offset, float reach, Fine fine);  // `offset`: from the hull to the ball, and `away` as well
Touch touch_hull_capsule(const Hull& hull, Quat turn, Vec3 line, float skin, Vec3 offset, float reach, Fine fine);  // `line`: half of it, as the world sees it

}  // namespace engine::rigid

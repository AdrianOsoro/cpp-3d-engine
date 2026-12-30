// Where a straight line first meets a solid. Only geometry, like touch.hpp; for ground of triangles there is Ground::stops().
#pragma once

#include "engine/rigid/touch.hpp"

namespace engine::rigid {

// The part of the way from `from` by `way` after which it enters the solid, which stands in the middle and is turned by `turn`: 1 if it never
// does. A line that begins inside does not see the solid, so one can look out of whatever one is in.
float enters(const Solid& solid, Quat turn, Vec3 from, Vec3 way);

}  // namespace engine::rigid

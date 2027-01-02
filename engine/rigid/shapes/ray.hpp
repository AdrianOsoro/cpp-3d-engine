// Where a straight line, or a ball that flies along one, first meets a solid. Only geometry, like touch.hpp; for ground of triangles there is
// Ground::stops().
#pragma once

#include "engine/rigid/shapes/touch.hpp"

namespace engine::rigid {

// The part of the way from `from` by `way` after which it enters the solid, which stands in the middle and is turned by `turn`: 1 if it never
// does. A line that begins inside does not see the solid, so one can look out of whatever one is in. `out`: gets the direction in which the surface
// faces there, of length 1, if the line meets it.
float enters(const Solid& solid, Quat turn, Vec3 from, Vec3 way, Vec3* out = nullptr);

// The same for the solid made thicker: each face of a box `thicker` metres farther out, and so the skin of what is round; a hull as if a ball
// of that radius rolled all over it, for at a sharp edge its faces would meet far outside.
float enters_thick(const Solid& solid, float thicker, Quat turn, Vec3 from, Vec3 way, Vec3* out = nullptr);

// The same for a ball whose middle flies that way: after which part does it touch? `out` points from there to the ball's middle.
float ball_enters(const Solid& solid, Quat turn, Vec3 from, Vec3 way, float radius, Vec3* out = nullptr);

// The same for a rod with round ends, `skin` thick all round a line that goes from the middle to `half_line` and as far the other way.
float enters_rod(Vec3 half_line, float skin, Vec3 from, Vec3 way);

// The point of the solid, from its middle, that is nearest to `at`; `at` itself if that is inside.
Vec3 nearest_in(const Solid& solid, Quat turn, Vec3 at);

}  // namespace engine::rigid

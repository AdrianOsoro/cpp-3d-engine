// How near a point is to a hull, and when something that flies meets one. Only geometry; all is asked as the hull sees it, from its middle.
#pragma once

#include "engine/rigid/shapes/hull.hpp"

namespace engine::rigid {

struct NearHull {
    Vec3 at;        // the nearest place on its surface
    Vec3 out;       // from there to the point, length 1; from inside the way out
    float far = 0;  // below 0: so deep inside
};
NearHull nearest_on(const Hull& hull, Vec3 point);

// As enters() and ball_enters() in ray.hpp. `thicker`: metres by which each face stands farther out.
float enters_hull(const Hull& hull, Vec3 from, Vec3 way, float thicker, Vec3* out);
float ball_enters_hull(const Hull& hull, Vec3 from, Vec3 way, float radius, Vec3* out);

}  // namespace engine::rigid

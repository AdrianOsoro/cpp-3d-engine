// The light of a surface in the corners of cells: that part of surface.hpp which needs to know how those shade each other.
#include <algorithm>

#include "engine/view/surface.hpp"
#include "engine/voxel/corners.hpp"

namespace engine {

namespace {

Vec3 times(Vec3 a, Vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }

}  // namespace

Vec3 thrown_back(const Daylight& day, const Material& m, Vec3 normal, Vec3 from_eye, float open, const Reaches& reaches) {
    const Vec3 colour{m.red, m.green, m.blue}, to_eye = unit(from_eye) * -1;
    const float across = std::max(dot(normal, to_eye), 1e-4F);
    const auto [mirrored, inside] = back_from_around(m, across);
    const Vec3 around = (times(sky_light_on(day, normal), inside) + times(soft_sky_towards(day, normal * (2 * across) - to_eye, m.rough), mirrored)) * reaches.sky + times(reaches.glow, inside + mirrored);
    return times(day.sun_light, back_from_sun(m, normal, to_eye, day.to_sun)) + times(around, with_light_thrown_back(open, colour));
}

}  // namespace engine

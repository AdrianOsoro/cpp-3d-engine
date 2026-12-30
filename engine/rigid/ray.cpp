#include "engine/rigid/ray.hpp"

#include <algorithm>
#include <cmath>

namespace engine::rigid {

namespace {

float enters_ball(Vec3 from, Vec3 way, float radius) {
    const float a = dot(way, way), b = dot(from, way), c = dot(from, from) - radius * radius, under = b * b - a * c;
    if (c <= 0 || b >= 0 || under < 0) {  // inside, on the way out, or past it
        return 1;
    }
    return std::min((-b - std::sqrt(under)) / a, 1.0f);
}

// Between three pairs of planes: it is in the box from when it is past the last near one until it is past the first far one.
float enters_box(Vec3 from, Vec3 way, Vec3 half) {
    float in = 0, out = 1;
    bool outside = false;
    const auto between = [&](float at, float by, float most) {
        outside |= std::abs(at) > most;
        if (by == 0) {
            out = std::abs(at) > most ? -1.0f : out;
            return;
        }
        const float one = (-most - at) / by, other = (most - at) / by;
        in = std::max(in, std::min(one, other)), out = std::min(out, std::max(one, other));
    };
    between(from.x, way.x, half.x), between(from.y, way.y, half.y), between(from.z, way.z, half.z);
    return outside && in <= out ? in : 1;
}

// Its two ends are balls, and between them is a cylinder.
float enters_capsule(Vec3 from, Vec3 way, float skin, float line) {
    const Vec3 nearest{0, std::clamp(from.y, -line, line), 0};
    if (dot(from - nearest, from - nearest) <= skin * skin) {
        return 1;
    }
    float first = std::min(enters_ball(from - Vec3{0, line, 0}, way, skin), enters_ball(from + Vec3{0, line, 0}, way, skin));
    const float a = way.x * way.x + way.z * way.z, b = from.x * way.x + from.z * way.z, c = from.x * from.x + from.z * from.z - skin * skin, under = b * b - a * c;
    if (a > 0 && b < 0 && c > 0 && under >= 0) {
        const float at = (-b - std::sqrt(under)) / a;
        if (at < first && std::abs(from.y + way.y * at) <= line) {
            first = at;
        }
    }
    return first;
}

}  // namespace

float enters(const Solid& solid, Quat turn, Vec3 from, Vec3 way) {
    from = turned(back(turn), from), way = turned(back(turn), way);
    switch (solid.shape) {
        case Shape::ball: return enters_ball(from, way, solid.half.x);
        case Shape::capsule: return enters_capsule(from, way, solid.half.x, solid.half.y);
        case Shape::box: break;
    }
    return enters_box(from, way, solid.half);
}

}  // namespace engine::rigid

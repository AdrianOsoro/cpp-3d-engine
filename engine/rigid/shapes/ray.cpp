#include "engine/rigid/shapes/ray.hpp"

#include <algorithm>
#include <cmath>

#include "engine/rigid/shapes/hull_near.hpp"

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

float turned_out(Quat turn, float at, Vec3* out) {
    if (out != nullptr && at < 1) {
        *out = turned(turn, *out);
    }
    return at;
}

// Which way the surface faces at a point on it.
Vec3 faces(const Solid& solid, Vec3 at) {
    if (solid.shape != Shape::box) {
        const float half = solid.shape == Shape::capsule ? solid.half.y : 0;
        return unit(at - Vec3{0, std::clamp(at.y, -half, half), 0});
    }
    const Vec3 under{solid.half.x - std::abs(at.x), solid.half.y - std::abs(at.y), solid.half.z - std::abs(at.z)};  // how far below each pair of faces
    if (under.x <= under.y && under.x <= under.z) {
        return {std::copysign(1.0f, at.x), 0, 0};
    }
    return under.y <= under.z ? Vec3{0, std::copysign(1.0f, at.y), 0} : Vec3{0, 0, std::copysign(1.0f, at.z)};
}

// The box made thicker by `radius` all round, with round edges: three boxes, each longer one way, and a rod along each of the twelve edges.
float enters_thick_box(Vec3 from, Vec3 way, Vec3 half, float radius) {
    float first = std::min({enters_box(from, way, half + Vec3{radius, 0, 0}), enters_box(from, way, half + Vec3{0, radius, 0}), enters_box(from, way, half + Vec3{0, 0, radius})});
    for (const float one : {-1.0f, 1.0f}) {
        for (const float two : {-1.0f, 1.0f}) {
            first = std::min({first, enters_rod({half.x, 0, 0}, radius, from - Vec3{0, half.y * one, half.z * two}, way), enters_rod({0, half.y, 0}, radius, from - Vec3{half.x * one, 0, half.z * two}, way),
                              enters_rod({0, 0, half.z}, radius, from - Vec3{half.x * one, half.y * two, 0}, way)});
        }
    }
    return first;
}

Vec3 nearest_in(const Solid& solid, Vec3 at) {
    if (solid.shape == Shape::hull) {
        const NearHull near = nearest_on(*solid.hull, at);
        return near.far > 0 ? near.at : at;
    }
    const Vec3 h = solid.half;
    if (solid.shape == Shape::box) {
        return {std::clamp(at.x, -h.x, h.x), std::clamp(at.y, -h.y, h.y), std::clamp(at.z, -h.z, h.z)};
    }
    const float half = solid.shape == Shape::capsule ? h.y : 0;
    const Vec3 line{0, std::clamp(at.y, -half, half), 0}, off = at - line;
    const float far = length(off);
    return far <= h.x ? at : line + off * (h.x / far);
}

}  // namespace

// Its two ends are balls, and between them is a cylinder.
float enters_rod(Vec3 half_line, float skin, Vec3 from, Vec3 way) {
    // Most miss, and for that no root and no division is needed: who never comes near the endless line through the rod does not come near the rod.
    constexpr float kRounding = 1.001f;
    const Vec3 across_both = cross(way, half_line);
    if (const float off = dot(from, across_both); off * off > skin * skin * dot(across_both, across_both) * kRounding) {
        return 1;
    }
    const float half = length(half_line);
    const Vec3 along = half > 0 ? half_line * (1 / half) : Vec3{0, 1, 0};
    const float up = dot(from, along), climbs = dot(way, along);
    const Vec3 nearest = from - along * std::clamp(up, -half, half);
    if (dot(nearest, nearest) <= skin * skin) {
        return 1;
    }
    float first = std::min(enters_ball(from - half_line, way, skin), enters_ball(from + half_line, way, skin));
    const Vec3 beside = from - along * up, across = way - along * climbs;
    const float a = dot(across, across), b = dot(beside, across), c = dot(beside, beside) - skin * skin, under = b * b - a * c;
    if (a > 0 && b < 0 && c > 0 && under >= 0) {
        const float at = (-b - std::sqrt(under)) / a;
        if (at < first && std::abs(up + climbs * at) <= half) {
            first = at;
        }
    }
    return first;
}

Vec3 nearest_in(const Solid& solid, Quat turn, Vec3 at) { return turned(turn, nearest_in(solid, turned(back(turn), at))); }

float enters(const Solid& solid, Quat turn, Vec3 from, Vec3 way, Vec3* out) {
    from = turned(back(turn), from), way = turned(back(turn), way);
    if (solid.shape == Shape::hull) {
        const float at = enters_hull(*solid.hull, from, way, 0, out);
        return turned_out(turn, at, out);
    }
    const float at = solid.shape == Shape::ball ? enters_ball(from, way, solid.half.x) : solid.shape == Shape::capsule ? enters_rod({0, solid.half.y, 0}, solid.half.x, from, way) : enters_box(from, way, solid.half);
    if (out != nullptr && at < 1) {
        *out = turned(turn, faces(solid, from + way * at));
    }
    return at;
}

float enters_thick(const Solid& solid, float thicker, Quat turn, Vec3 from, Vec3 way, Vec3* out) {
    if (solid.shape == Shape::hull) {
        from = turned(back(turn), from), way = turned(back(turn), way);  // round its edges: faces that only moved outwards would meet far in front of a sharp one
        const float at = thicker > 0 ? ball_enters_hull(*solid.hull, from, way, thicker, out) : enters_hull(*solid.hull, from, way, 0, out);
        return turned_out(turn, at, out);
    }
    Solid grown = solid;
    grown.half = grown.half + (grown.shape == Shape::box ? Vec3{thicker, thicker, thicker} : Vec3{thicker, 0, 0});
    return enters(grown, turn, from, way, out);
}

float ball_enters(const Solid& solid, Quat turn, Vec3 from, Vec3 way, float radius, Vec3* out) {
    if (solid.shape == Shape::hull) {
        const float at = ball_enters_hull(*solid.hull, turned(back(turn), from), turned(back(turn), way), radius, out);
        return turned_out(turn, at, out);
    }
    if (solid.shape != Shape::box) {
        Solid grown = solid;
        grown.half.x += radius;
        return enters(grown, turn, from, way, out);
    }
    from = turned(back(turn), from), way = turned(back(turn), way);
    if (const Vec3 off = from - nearest_in(solid, from); dot(off, off) <= radius * radius) {
        return 1;
    }
    const float at = enters_thick_box(from, way, solid.half, radius);
    if (out != nullptr && at < 1) {
        const Vec3 middle = from + way * at;
        *out = turned(turn, unit(middle - nearest_in(solid, middle)));
    }
    return at;
}

}  // namespace engine::rigid

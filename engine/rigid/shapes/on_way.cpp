#include "engine/rigid/shapes/on_way.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

#include "engine/rigid/shapes/hull.hpp"

namespace engine::rigid {

namespace {

// The way of a middle past a ball: from which share of it to which it is within `reach` of the ball's middle. `to`: where the way ends, from there.
struct Shares {
    float from, to;
};
Shares near_part(Vec3 to, Vec3 way, float reach) {
    const Vec3 from = to - way;
    const float a = dot(way, way), b = dot(from, way), under = b * b - a * (dot(from, from) - reach * reach);
    if (a <= 0 || under < 0) {
        return {1, 0};
    }
    const float root = std::sqrt(under);
    return {std::max((-b - root) / a, 0.0f), std::min((-b + root) / a, 1.0f)};
}

}  // namespace

float thinnest(const Solid& solid) { return solid.shape == Shape::hull ? solid.hull->thinnest() : solid.shape == Shape::box ? std::min({solid.half.x, solid.half.y, solid.half.z}) : solid.half.x; }

bool touches(const Solid& a, const Transform& at, const Solid& b, const Transform& where, float reach) {
    const Touch t = touch(a, at.turn, b, where.turn, where.at - at.at, reach);
    return std::ranges::any_of(std::span(t.point).first(static_cast<std::size_t>(t.count)), [&](const TouchPoint& p) { return p.gap < reach; });
}

bool touches_on_way(const Solid& a, const Transform& at, const Solid& b, const Transform& end, Vec3 way, float reach, Places* looked) {
    constexpr float kLeast = 1e-6f;
    Places own;
    Places& p = looked != nullptr ? *looked : own;
    const Shares near = near_part(end.at - at.at, way, length(outside(a)) + length(outside(b)) + reach);
    if (near.from > near.to) {
        return false;
    }
    const float part = near.to - near.from;
    p.wanted = std::ceil(part * length(way) / std::max(thinnest(b), kLeast));
    const float places = std::clamp(p.wanted, 1.0f, p.most);
    for (float i = 0; i <= places; ++i) {
        if (touches(a, at, b, {end.at + way * (near.from + part * i / places - 1), end.turn}, reach)) {
            return true;
        }
    }
    return false;
}

}  // namespace engine::rigid

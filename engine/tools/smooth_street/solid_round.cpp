// Mouldings, things turned on a lathe, bars and spires.
#include <algorithm>
#include <cmath>
#include <numbers>

#include "engine/tools/smooth_street/solid.hpp"

namespace street {

using engine::cross;
using engine::dot;
using engine::Shape;
using engine::unit;

namespace {

constexpr float kRound = 2 * std::numbers::pi_v<float>;

void triangle(Shape& to, std::uint32_t a, std::uint32_t b, std::uint32_t c) {
    constexpr float kNothing = 1e-7F;
    if (length(cross(to.corners[b].at - to.corners[a].at, to.corners[c].at - to.corners[a].at)) > kNothing) {
        to.triangles.insert(to.triangles.end(), {a, b, c});
    }
}

}  // namespace

void moulding(Solid& to, Stuff stuff, std::span<const Point> path, bool closed, double height, const Profile& profile) {
    const std::size_t count = path.size();
    // Out of each corner, so long that both walls get the profile at its true distance.
    const auto corner = [&](std::size_t i) {
        const bool first = !closed && i == 0, last = !closed && i + 1 == count;
        const Point after = last ? Point{} : right_of(unit(path[(i + 1) % count] - path[i])), before = first ? Point{} : right_of(unit(path[i] - path[(i + count - 1) % count]));
        if (first || last) {
            return first ? after : before;
        }
        constexpr double kSharpest = 0.25;  // or the point of a very sharp corner would reach far out
        return (before + after) * (1 / std::max(1 + dot(before, after), kSharpest));
    };
    const auto at = [&](std::size_t i, const std::array<float, 2>& p) {
        const Point flat = path[i % count] + corner(i % count) * static_cast<double>(p[0]);
        return Vec3{static_cast<float>(flat.x), static_cast<float>(height) + p[1], static_cast<float>(flat.z)};
    };
    for (std::size_t i = 0; i < (closed ? count : count - 1); ++i) {
        for (std::size_t j = 0; j + 1 < profile.size(); ++j) {
            face(to, stuff, {at(i, profile[j]), at(i + 1, profile[j]), at(i + 1, profile[j + 1]), at(i, profile[j + 1])});
        }
    }
    if (closed) {
        return;
    }
    // Its two ends, as fans round the middle of the wall behind it.
    for (const bool left : {true, false}) {
        const std::size_t i = left ? 0 : count - 1;
        const Vec3 behind = at(i, {0, (profile.front()[1] + profile.back()[1]) / 2});
        for (std::size_t j = 0; j + 1 < profile.size(); ++j) {
            const Vec3 a = at(i, profile[j]), b = at(i, profile[j + 1]);
            left ? face(to, stuff, {behind, a, b}) : face(to, stuff, {behind, b, a});
        }
    }
}

void turned(Solid& to, Stuff stuff, const Front& front, const Profile& profile, int parts, bool smooth, float from, float part) {
    Shape& shape = to.of(stuff);
    const float metres = metres_of(stuff);
    const int pieces = std::max(1, static_cast<int>(std::lround(static_cast<float>(parts) * part)));
    float gone = 0;
    for (std::size_t j = 0; j + 1 < profile.size(); ++j) {
        const auto [r0, y0] = profile[j];
        const auto [r1, y1] = profile[j + 1];
        const float long_ = std::hypot(r1 - r0, y1 - y0);
        if (long_ < 1e-5F) {
            continue;
        }
        const auto first = static_cast<std::uint32_t>(shape.corners.size());
        const float around = std::max(1.0F, std::round(std::max(r0, r1) * kRound / metres));  // whole pictures, or there would be a seam
        // Which way the line looks by itself; where the next one goes on nearly straight, both share what lies between.
        const auto look = [&](std::size_t k) {
            const float r = profile[k + 1][0] - profile[k][0], y = profile[k + 1][1] - profile[k][1], l = std::max(std::hypot(r, y), 1e-6F);
            return std::array{y / l, -r / l};
        };
        const auto shared = [&](std::size_t k, bool other_exists, std::size_t other) {
            const auto own = look(k);
            constexpr float kNearlyStraight = 0.8F;
            if (!smooth || !other_exists) {
                return own;
            }
            const auto next = look(other);
            if (own[0] * next[0] + own[1] * next[1] < kNearlyStraight) {
                return own;
            }
            const float l = std::hypot(own[0] + next[0], own[1] + next[1]);
            return std::array{(own[0] + next[0]) / l, (own[1] + next[1]) / l};
        };
        const auto below = shared(j, j > 0, j - 1), above = shared(j, j + 2 < profile.size(), j + 1);
        for (int i = 0; i < pieces; ++i) {
            for (int side = 0; side < 2; ++side) {
                const float t = from + static_cast<float>(i + side) / static_cast<float>(parts), angle = t * kRound;
                const float flat = (smooth ? t : from + (static_cast<float>(i) + 0.5F) / static_cast<float>(parts)) * kRound;
                const auto way = [&](float a) { return front.right * std::sin(a) + front.out * std::cos(a); };
                const Vec3 along = front.right * std::cos(flat) - front.out * std::sin(flat);
                for (int upper = 0; upper < 2; ++upper) {
                    const float r = upper == 0 ? r0 : r1, y = upper == 0 ? y0 : y1;
                    const auto normal = upper == 0 ? below : above;
                    shape.corners.push_back({.at = front.at + way(angle) * r + front.up * y, .normal = unit(way(flat) * normal[0] + front.up * normal[1]), .texture = {t * around, -(gone + (upper == 0 ? 0 : long_)) / metres}, .along = {along.x, along.y, along.z, -1}});
                }
            }
            const std::uint32_t a = first + static_cast<std::uint32_t>(i) * 4;
            triangle(shape, a, a + 2, a + 3), triangle(shape, a, a + 3, a + 1);
        }
        gone += long_;
    }
}

void bar(Solid& to, Stuff stuff, Vec3 from, Vec3 into, float radius, int parts) { bars(to, stuff, std::array{from, into}, radius, parts); }

void bars(Solid& to, Stuff stuff, std::span<const Vec3> path, float radius, int parts) {
    Shape& shape = to.of(stuff);
    const float metres = metres_of(stuff);
    const auto first = static_cast<std::uint32_t>(shape.corners.size());
    float gone = 0;
    Vec3 side;
    for (std::size_t i = 0; i < path.size(); ++i) {
        const Vec3 way = unit(path[std::min(i + 1, path.size() - 1)] - path[i == 0 ? 0 : i - 1]);
        if (i == 0) {
            side = unit(cross(way, std::abs(way.y) < 0.9F ? Vec3{0, 1, 0} : Vec3{1, 0, 0}));
        } else {
            gone += length(path[i] - path[i - 1]);
            side = unit(side - way * dot(side, way));
        }
        const Vec3 other = cross(way, side);
        for (int k = 0; k <= parts; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(parts), angle = t * kRound;
            const Vec3 out = side * std::cos(angle) + other * std::sin(angle), along = other * std::cos(angle) - side * std::sin(angle);
            shape.corners.push_back({.at = path[i] + out * radius, .normal = out, .texture = {t, gone / metres}, .along = {along.x, along.y, along.z, 1}});
        }
    }
    const auto row = static_cast<std::uint32_t>(parts + 1);
    for (std::uint32_t i = 0; i + 1 < path.size(); ++i) {
        for (std::uint32_t k = 0; k < static_cast<std::uint32_t>(parts); ++k) {
            const std::uint32_t a = first + i * row + k;
            triangle(shape, a, a + 1, a + row + 1), triangle(shape, a, a + row + 1, a + row);
        }
    }
}

void spire(Solid& to, Stuff stuff, const Front& front, float radius, float high, int sides, float turned_by, float top_radius) {
    const auto at = [&](int i, float r, float y) {
        const float angle = (static_cast<float>(i) + turned_by) / static_cast<float>(sides) * kRound;
        return front.at + (front.right * std::sin(angle) + front.out * std::cos(angle)) * r + front.up * y;
    };
    for (int i = 0; i < sides; ++i) {
        if (top_radius > 0) {
            face(to, stuff, {at(i, radius, 0), at(i + 1, radius, 0), at(i + 1, top_radius, high), at(i, top_radius, high)});
        } else {
            face(to, stuff, {at(i, radius, 0), at(i + 1, radius, 0), at(i, 0, high)});
        }
    }
}

}  // namespace street

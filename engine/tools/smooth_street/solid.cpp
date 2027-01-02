#include "engine/tools/smooth_street/solid.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <numbers>

namespace street {

using engine::cross;
using engine::dot;
using engine::Shape;
using engine::ShapeCorner;
using engine::unit;

namespace {

constexpr Vec3 kUp{0, 1, 0};

struct Lie {  // how a picture lies on a surface
    Vec3 right, down;
};
Lie lie_on(Vec3 normal) {
    constexpr float kSteep = 0.97F;
    const Vec3 right = std::abs(normal.y) < kSteep ? unit(cross(kUp, normal)) : Vec3{static_cast<float>(kAlongFlinders.x), 0, static_cast<float>(kAlongFlinders.z)};
    const Vec3 level = unit(right - normal * dot(right, normal));
    return {level, cross(normal, level) * -1};
}
ShapeCorner corner_on(Vec3 at, Vec3 normal, const Lie& lie, float metres) {
    return {.at = at, .normal = normal, .texture = {dot(at, lie.right) / metres, dot(at, lie.down) / metres}, .along = {lie.right.x, lie.right.y, lie.right.z, -1}};
}

Vec3 normal_of(std::span<const Vec3> corners) {
    Vec3 sum;
    for (std::size_t i = 1; i + 1 < corners.size(); ++i) {
        sum = sum + cross(corners[i] - corners[0], corners[i + 1] - corners[0]);
    }
    return sum;
}
std::uint32_t count_of(const Shape& shape) { return static_cast<std::uint32_t>(shape.corners.size()); }

// Two triangles between four corners that are there already, but none that has no surface.
void square(Shape& to, std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t d) {
    constexpr float kNothing = 1e-7F;
    const auto at = [&](std::uint32_t i) { return to.corners[i].at; };
    for (const std::array<std::uint32_t, 3>& t : {std::array{a, b, c}, std::array{a, c, d}}) {
        if (length(cross(at(t[1]) - at(t[0]), at(t[2]) - at(t[0]))) > kNothing) {
            to.triangles.insert(to.triangles.end(), t.begin(), t.end());
        }
    }
}

}  // namespace

Front Front::turned_left(float radians) const {
    const float c = std::cos(radians), s = std::sin(radians);
    return {at, right * c - out * s, up, out * c + right * s};
}

Vec3 spot(double u, double v, double height) {
    const Point p = in_grid(u, v);
    return {static_cast<float>(p.x), static_cast<float>(height), static_cast<float>(p.z)};
}
Front standing(double u, double v, double height) {
    return {spot(u, v, height), {static_cast<float>(kAlongFlinders.x), 0, static_cast<float>(kAlongFlinders.z)}, {0, 1, 0}, {static_cast<float>(kAlongSwanston.x), 0, static_cast<float>(kAlongSwanston.z)}};
}
Front front_along(Point from, Point to, double height) {
    const Point way = unit(to - from);
    const Vec3 right{static_cast<float>(way.x), 0, static_cast<float>(way.z)};
    return {{static_cast<float>(from.x), static_cast<float>(height), static_cast<float>(from.z)}, right, kUp, cross(right, kUp)};
}

void Solid::add(const Solid& other) {
    for (std::size_t i = 0; i < kStuffs; ++i) {
        const auto first = count_of(shapes[i]);
        shapes[i].corners.insert(shapes[i].corners.end(), other.shapes[i].corners.begin(), other.shapes[i].corners.end());
        std::ranges::transform(other.shapes[i].triangles, std::back_inserter(shapes[i].triangles), [&](std::uint32_t corner) { return corner + first; });
    }
}
std::size_t Solid::triangles() const {
    std::size_t out = 0;
    for (const Shape& shape : shapes) {
        out += shape.triangles.size() / 3;
    }
    return out;
}

void face(Solid& to, Stuff stuff, std::span<const Vec3> corners) {
    constexpr float kNothing = 1e-7F;
    const Vec3 sum = normal_of(corners);
    if (length(sum) < kNothing) {
        return;
    }
    const Vec3 normal = unit(sum);
    const Lie lie = lie_on(normal);
    Shape& shape = to.of(stuff);
    const std::uint32_t first = count_of(shape);
    for (const Vec3 at : corners) {
        shape.corners.push_back(corner_on(at, normal, lie, metres_of(stuff)));
    }
    for (std::uint32_t i = 1; i + 1 < corners.size(); ++i) {
        if (length(cross(corners[i] - corners[0], corners[i + 1] - corners[0])) > kNothing) {
            shape.triangles.insert(shape.triangles.end(), {first, first + i, first + i + 1});
        }
    }
}
void face(Solid& to, Stuff stuff, std::initializer_list<Vec3> corners) { face(to, stuff, std::span(corners.begin(), corners.size())); }

void picture(Solid& to, Stuff stuff, const std::array<Vec3, 4>& corners, std::array<float, 4> part) {
    Shape& shape = to.of(stuff);
    const std::uint32_t first = count_of(shape);
    const Vec3 right = unit(corners[1] - corners[0]), normal = unit(cross(corners[1] - corners[0], corners[3] - corners[0]));
    const std::array<std::array<float, 2>, 4> places{{{part[0], part[3]}, {part[2], part[3]}, {part[2], part[1]}, {part[0], part[1]}}};
    for (std::size_t i = 0; i < 4; ++i) {
        shape.corners.push_back({.at = corners[i], .normal = normal, .texture = places[i], .along = {right.x, right.y, right.z, -1}});
    }
    square(shape, first, first + 1, first + 2, first + 3);
}

void box(Solid& to, Stuff stuff, const Front& f, Vec3 a, Vec3 b, unsigned without) {
    face(to, stuff, {f(a.x, a.y, b.z), f(b.x, a.y, b.z), f(b.x, b.y, b.z), f(a.x, b.y, b.z)});
    if ((without & kNoBack) == 0) {
        face(to, stuff, {f(b.x, a.y, a.z), f(a.x, a.y, a.z), f(a.x, b.y, a.z), f(b.x, b.y, a.z)});
    }
    if ((without & kNoSides) == 0) {
        face(to, stuff, {f(b.x, a.y, b.z), f(b.x, a.y, a.z), f(b.x, b.y, a.z), f(b.x, b.y, b.z)});
        face(to, stuff, {f(a.x, a.y, a.z), f(a.x, a.y, b.z), f(a.x, b.y, b.z), f(a.x, b.y, a.z)});
    }
    if ((without & kNoTop) == 0) {
        face(to, stuff, {f(a.x, b.y, b.z), f(b.x, b.y, b.z), f(b.x, b.y, a.z), f(a.x, b.y, a.z)});
    }
    if ((without & kNoBottom) == 0) {
        face(to, stuff, {f(a.x, a.y, a.z), f(b.x, a.y, a.z), f(b.x, a.y, b.z), f(a.x, a.y, b.z)});
    }
}

void walls(Solid& to, Stuff stuff, std::span<const Point> outline, double low, double high) {
    for (std::size_t i = 0; i < outline.size(); ++i) {
        const Point a = outline[i], b = outline[(i + 1) % outline.size()];
        const Front f = front_along(a, b, low);
        const auto wide = static_cast<float>(length(b - a)), tall = static_cast<float>(high - low);
        face(to, stuff, {f(0, 0, 0), f(wide, 0, 0), f(wide, tall, 0), f(0, tall, 0)});
    }
}

void lid(Solid& to, Stuff stuff, std::span<const Point> outline, std::span<const Line> holes, double height, bool looks_up) {
    Shape& shape = to.of(stuff);
    const std::uint32_t first = count_of(shape);
    const Vec3 normal = kUp * (looks_up ? 1.0F : -1.0F);
    const Lie lie = lie_on(normal);
    const auto add = [&](std::span<const Point> points) {
        for (const Point p : points) {
            shape.corners.push_back(corner_on({static_cast<float>(p.x), static_cast<float>(height), static_cast<float>(p.z)}, normal, lie, metres_of(stuff)));
        }
    };
    add(outline);
    for (const Line& hole : holes) {
        add(hole);
    }
    for (const auto& [a, b, c] : triangles_of(outline, holes)) {
        shape.triangles.insert(shape.triangles.end(), {first + a, first + (looks_up ? b : c), first + (looks_up ? c : b)});
    }
}

std::vector<std::array<float, 2>> arch_of(const Hole& hole, int parts) {
    const float half = (hole.right - hole.left) / 2, middle = (hole.left + hole.right) / 2;
    if (!(hole.rise > 0)) {
        return {{hole.left, hole.high}, {hole.right, hole.high}};
    }
    // A piece of a circle through both ends and the top. Its middle lies so far below the top:
    const float radius = (half * half + hole.rise * hole.rise) / (2 * hole.rise), reach = hole.rise >= radius ? std::numbers::pi_v<float> / 2 : std::asin(std::min(1.0F, half / radius));
    if (parts == 0) {
        constexpr float kChord = 0.35F;  // metres
        parts = 2 * std::clamp(static_cast<int>(std::ceil(radius * reach / kChord)), 4, 14);
    }
    std::vector<std::array<float, 2>> out;
    for (int i = 0; i <= parts; ++i) {
        const float angle = reach * (2 * static_cast<float>(i) / static_cast<float>(parts) - 1);
        out.push_back({middle + radius * std::sin(angle), hole.high - radius + radius * std::cos(angle)});
    }
    out.front() = {hole.left, hole.high - hole.rise}, out.back() = {hole.right, hole.high - hole.rise};
    out[static_cast<std::size_t>(parts) / 2] = {middle, hole.high};
    return out;
}

void pierced(Solid& to, Stuff wall, Stuff sides, const Front& f, float wide, float high, std::span<const Hole> holes, float deep) {
    std::vector<float> xs{0, wide}, ys{0, high};
    for (const Hole& o : holes) {
        xs.insert(xs.end(), {o.left, o.right}), ys.insert(ys.end(), {std::max(o.low, 0.0F), o.high});
        if (o.rise > 0) {
            xs.push_back((o.left + o.right) / 2), ys.push_back(o.high - o.rise);
        }
    }
    constexpr float kSame = 1e-4F;
    for (std::vector<float>* const all : {&xs, &ys}) {
        std::ranges::sort(*all);
        all->erase(std::ranges::unique(*all, [](float a, float b) { return b - a < kSame; }).begin(), all->end());
    }
    for (std::size_t j = 0; j + 1 < ys.size(); ++j) {
        for (std::size_t i = 0; i + 1 < xs.size(); ++i) {
            const float x = (xs[i] + xs[i + 1]) / 2, y = (ys[j] + ys[j + 1]) / 2;
            if (std::ranges::none_of(holes, [&](const Hole& o) { return x > o.left && x < o.right && y > o.low && y < o.high; })) {
                face(to, wall, {f(xs[i], ys[j], 0), f(xs[i + 1], ys[j], 0), f(xs[i + 1], ys[j + 1], 0), f(xs[i], ys[j + 1], 0)});
            }
        }
    }
    for (const Hole& o : holes) {
        const auto arch = arch_of(o);
        const float low = std::max(o.low, 0.0F), spring = o.high - o.rise;
        face(to, sides, {f(o.left, low, 0), f(o.left, low, -deep), f(o.left, spring, -deep), f(o.left, spring, 0)});
        face(to, sides, {f(o.right, low, -deep), f(o.right, low, 0), f(o.right, spring, 0), f(o.right, spring, -deep)});
        if (o.low > 0) {
            face(to, sides, {f(o.left, low, 0), f(o.right, low, 0), f(o.right, low, -deep), f(o.left, low, -deep)});
        }
        for (std::size_t i = 0; i + 1 < arch.size(); ++i) {
            const auto [x0, y0] = arch[i];
            const auto [x1, y1] = arch[i + 1];
            face(to, sides, {f(x0, y0, -deep), f(x1, y1, -deep), f(x1, y1, 0), f(x0, y0, 0)});
            if (o.rise > 0) {  // what is left of the wall beside the arch, as a fan from its upper corner
                const float side = i < arch.size() / 2 ? o.left : o.right;
                face(to, wall, {f(side, o.high, 0), f(x0, y0, 0), f(x1, y1, 0)});
            }
        }
    }
}

void pane(Solid& to, Stuff stuff, const Front& f, const Hole& hole, float back) {
    std::vector<Vec3> corners{f(hole.left, hole.low, -back), f(hole.right, hole.low, -back)};
    const auto arch = arch_of(hole);
    for (auto it = arch.rbegin(); it != arch.rend(); ++it) {
        corners.push_back(f((*it)[0], (*it)[1], -back));
    }
    face(to, stuff, corners);
}

void arch_band(Solid& to, Stuff stuff, const Front& f, const Hole& hole, float thick, float out, int wedges) {
    const float half = (hole.right - hole.left) / 2, radius = (half * half + hole.rise * hole.rise) / (2 * hole.rise);
    const Vec3 middle{(hole.left + hole.right) / 2, hole.high - radius, 0};
    const auto arch = arch_of(hole, wedges > 0 ? wedges * 2 : 0);
    const auto beyond = [&](std::array<float, 2> p) {
        const float by = (radius + thick) / radius;
        return std::array{middle.x + (p[0] - middle.x) * by, middle.y + (p[1] - middle.y) * by};
    };
    for (std::size_t i = 0; i + 1 < arch.size(); ++i) {
        constexpr float kJoint = 0.6F;  // every other wedge stands out a little less, so that one sees them
        const float z = wedges > 0 && i % 2 == 1 ? out * kJoint : out;
        const auto a = arch[i], b = arch[i + 1], c = beyond(b), d = beyond(a);
        face(to, stuff, {f(a[0], a[1], z), f(b[0], b[1], z), f(c[0], c[1], z), f(d[0], d[1], z)});
        face(to, stuff, {f(d[0], d[1], z), f(c[0], c[1], z), f(c[0], c[1], 0), f(d[0], d[1], 0)});
        face(to, stuff, {f(a[0], a[1], 0), f(b[0], b[1], 0), f(b[0], b[1], z), f(a[0], a[1], z)});
        if (wedges > 0 || i == 0) {
            face(to, stuff, {f(a[0], a[1], 0), f(a[0], a[1], z), f(d[0], d[1], z), f(d[0], d[1], 0)});
        }
        if (wedges > 0 || i + 2 == arch.size()) {
            face(to, stuff, {f(b[0], b[1], z), f(b[0], b[1], 0), f(c[0], c[1], 0), f(c[0], c[1], z)});
        }
    }
}

}  // namespace street

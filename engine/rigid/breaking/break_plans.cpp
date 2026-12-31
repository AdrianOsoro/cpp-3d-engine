// Ready ways to join the parts of something that can break.
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <utility>

#include "engine/rigid/breaking/breakable.hpp"

namespace engine::rigid {

namespace {

constexpr float kSame = 0.9995f;  // cosine: two directions that count as one

struct Side {  // of a box: which way it looks, its middle, and the halves of its edges
    Vec3 out, at;
    std::array<Vec3, 2> edge;
    std::array<float, 2> half;
};
std::array<Side, 6> sides_of(const BreakPart& p) {
    const std::array<Vec3, 3> axis{turned(p.at.turn, {1, 0, 0}), turned(p.at.turn, {0, 1, 0}), turned(p.at.turn, {0, 0, 1})};
    const std::array<float, 3> half{p.solid.half.x, p.solid.half.y, p.solid.half.z};
    std::array<Side, 6> out;
    for (std::size_t i = 0; i < 6; ++i) {
        const std::size_t k = i / 2, u = (k + 1) % 3, v = (k + 2) % 3;
        const Vec3 way = axis[k] * (i % 2 == 0 ? 1.0f : -1.0f);
        out[i] = {way, p.at.at + way * half[k], {axis[u], axis[v]}, {half[u], half[v]}};
    }
    return out;
}

}  // namespace

void join_flush(BreakPlan& plan, const Strength& strength, float gap) {
    std::vector<std::array<Side, 6>> sides;
    std::vector<float> reach;
    for (const BreakPart& p : plan.parts) {
        sides.push_back(sides_of(p));
        reach.push_back(std::sqrt(dot(p.solid.half, p.solid.half)));
    }
    std::vector<std::pair<std::uint32_t, std::uint32_t>> joined;
    joined.reserve(plan.seams.size());
    for (const BreakSeam& s : plan.seams) {
        joined.push_back(std::minmax(s.seam.one, s.seam.two));
    }
    std::ranges::sort(joined);
    for (std::uint32_t i = 0; i < plan.parts.size(); ++i) {
        for (std::uint32_t k = i + 1; k < plan.parts.size(); ++k) {
            const Vec3 way = plan.parts[k].at.at - plan.parts[i].at.at;
            const float near = reach[i] + reach[k] + gap;
            if (dot(way, way) > near * near || plan.parts[i].solid.shape != Shape::box || plan.parts[k].solid.shape != Shape::box || std::ranges::binary_search(joined, std::pair{i, k})) {
                continue;
            }
            for (const Side& a : sides[i]) {
                for (const Side& b : sides[k]) {
                    const Vec3 apart = b.at - a.at;
                    if (dot(a.out, b.out) > -kSame || std::abs(dot(apart, a.out)) > gap) {
                        continue;
                    }
                    const std::size_t same = std::abs(dot(a.edge[0], b.edge[0])) > kSame ? 0 : 1;  // which edge of b runs along the first of a
                    if (std::abs(dot(a.edge[0], b.edge[same])) < kSame) {
                        continue;  // turned against each other
                    }
                    std::array<float, 2> low, high;
                    for (std::size_t e = 0; e < 2; ++e) {
                        const float at = dot(apart, a.edge[e]), half = b.half[e == 0 ? same : 1 - same];
                        low[e] = std::max(-a.half[e], at - half), high[e] = std::min(a.half[e], at + half);
                    }
                    if (high[0] - low[0] > gap && high[1] - low[1] > gap) {
                        const Vec3 at = a.at + a.edge[0] * ((low[0] + high[0]) / 2) + a.edge[1] * ((low[1] + high[1]) / 2);
                        plan.seams.push_back({{i, k, at, a.edge[0] * ((high[0] - low[0]) / 2), a.edge[1] * ((high[1] - low[1]) / 2)}, strength});
                    }
                }
            }
        }
    }
}

BreakSeam nail(std::uint32_t one, std::uint32_t two, Vec3 at, Vec3 along, float wide, const Strength& strength) {
    const Vec3 side = unit(std::abs(along.y) * 2 < std::sqrt(dot(along, along)) ? cross(along, {0, 1, 0}) : cross(along, {1, 0, 0}));
    return {{one, two, at, side * (wide / 2), unit(cross(along, side)) * (wide / 2)}, strength};
}

std::vector<std::uint32_t> add_beam(BreakPlan& plan, Vec3 from, Vec3 to, Vec3 up, float wide, float high, int pieces, const Strength& strength, float density) {
    const Vec3 way = to - from;
    const float length = std::sqrt(dot(way, way));
    if (pieces < 1 || !(length > 0) || !(wide > 0) || !(high > 0)) {
        throw std::invalid_argument("a beam has a length, a thickness and at least one piece");
    }
    const Vec3 x = way * (1 / length), z = unit(cross(x, up)), y = cross(z, x);
    const Quat turn = turn_of({{Vec3{x.x, y.x, z.x}, Vec3{x.y, y.y, z.y}, Vec3{x.z, y.z, z.z}}});
    std::vector<std::uint32_t> out;
    const float each = length / static_cast<float>(pieces);
    for (int i = 0; i < pieces; ++i) {
        out.push_back(static_cast<std::uint32_t>(plan.parts.size()));
        plan.parts.push_back({.solid = {.half = {each / 2, high / 2, wide / 2}}, .at = {from + x * (each * (static_cast<float>(i) + 0.5f)), turn}, .density = density});
        if (i > 0) {
            plan.seams.push_back({{out.back() - 1, out.back(), from + x * (each * static_cast<float>(i)), z * (wide / 2), y * (high / 2)}, strength});
        }
    }
    return out;
}

}  // namespace engine::rigid

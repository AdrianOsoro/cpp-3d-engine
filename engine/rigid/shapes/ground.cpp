#include "engine/rigid/shapes/ground.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>
#include <tuple>

#include "engine/rigid/shapes/ground_search.hpp"
#include "engine/rigid/shapes/outline.hpp"
#include "engine/rigid/shapes/ray.hpp"

namespace engine::rigid {

namespace {

constexpr std::uint32_t kLeaf = 4;  // triangles that a node keeps for itself
constexpr float kNoSeam = 0.0001f;  // metres that a triangle reaches over its edge, so that nothing slips through between two

}  // namespace

Ground::Ground(std::span<const Vec3> corners, std::span<const std::uint32_t> triangles) {
    if (triangles.size() % 3 != 0 || std::ranges::any_of(triangles, [&](std::uint32_t c) { return c >= corners.size(); })) {
        throw std::invalid_argument("a triangle of the ground has a corner that is not there");
    }
    if (std::ranges::any_of(corners, [](Vec3 c) { return !std::isfinite(c.x) || !std::isfinite(c.y) || !std::isfinite(c.z); })) {
        throw std::invalid_argument("a corner of the ground is not a finite place");
    }
    // Corners at the same place become one.
    std::vector<std::uint32_t> order(corners.size()), name(corners.size());
    std::iota(order.begin(), order.end(), 0U);
    const auto key = [&](std::uint32_t i) { return std::tuple(corners[i].x, corners[i].y, corners[i].z, i); };
    std::ranges::sort(order, {}, key);
    for (const std::uint32_t i : order) {
        if (corners_.empty() || !(corners_.back() == corners[i])) {
            corners_.push_back(corners[i]);
        }
        name[i] = static_cast<std::uint32_t>(corners_.size() - 1);
    }
    for (std::size_t i = 0; i < triangles.size(); i += 3) {
        const std::array<std::uint32_t, 3> c{name[triangles[i]], name[triangles[i + 1]], name[triangles[i + 2]]};
        const Vec3 out = cross(corners_[c[1]] - corners_[c[0]], corners_[c[2]] - corners_[c[0]]);
        if (const float twice = length(out); twice > 1e-8f) {
            triangles_.push_back({c, out * (1 / twice)});
        }
    }
    if (triangles_.empty()) {
        return;
    }
    nodes_.reserve(triangles_.size());
    nodes_.emplace_back();
    build(0, 0, static_cast<std::uint32_t>(triangles_.size()));
    low_ = nodes_[0].low, high_ = nodes_[0].high;
    find_neighbours();
}

void Ground::build(std::uint32_t node, std::uint32_t first, std::uint32_t count) {
    Vec3 low = corners_[triangles_[first].corner[0]], high = low;
    for (std::uint32_t i = first; i < first + count; ++i) {
        for (const std::uint32_t c : triangles_[i].corner) {
            low = lowest(low, corners_[c]), high = highest(high, corners_[c]);
        }
    }
    nodes_[node] = {low, high, first, count};
    if (count <= kLeaf) {
        return;
    }
    const Vec3 wide = high - low;
    const std::size_t axis = wide.x >= wide.y && wide.x >= wide.z ? 0 : wide.y >= wide.z ? 1 : 2;
    const auto middle = [&](const Triangle& t) { return part(corners_[t.corner[0]], axis) + part(corners_[t.corner[1]], axis) + part(corners_[t.corner[2]], axis); };
    const auto begin = triangles_.begin() + first;
    // Sorted whole, with ties told apart, and not only cut in half: so it comes out the same with every standard library.
    std::sort(begin, begin + count, [&](const Triangle& a, const Triangle& b) { return std::tuple(middle(a), a.corner) < std::tuple(middle(b), b.corner); });
    const auto half = count / 2, below = static_cast<std::uint32_t>(nodes_.size());
    nodes_.resize(nodes_.size() + 2);
    nodes_[node].first = below, nodes_[node].count = 0;
    build(below, first, half);
    build(below + 1, first + half, count - half);
}

void Ground::find_neighbours() {
    std::vector<std::pair<std::uint32_t, std::uint32_t>> both;
    both.reserve(triangles_.size() * 6);
    for (const Triangle& t : triangles_) {
        for (std::size_t i = 0; i < 3; ++i) {
            both.emplace_back(t.corner[i], t.corner[(i + 1) % 3]);
            both.emplace_back(t.corner[(i + 1) % 3], t.corner[i]);
        }
    }
    std::ranges::sort(both);
    both.erase(std::unique(both.begin(), both.end()), both.end());
    neighbours_from_.assign(corners_.size() + 1, 0);
    for (const auto& [corner, neighbour] : both) {
        ++neighbours_from_[corner + 1];
        neighbours_.push_back(neighbour);
    }
    std::partial_sum(neighbours_from_.begin(), neighbours_from_.end(), neighbours_from_.begin());
}

float Ground::stops(Vec3 from, Vec3 way, float core, Vec3* out, Fine fine) const {
    float first = 1;
    const float no_seam = fine.of(kNoSeam);
    const Vec3 to = from + way, more{core + no_seam, core + no_seam, core + no_seam};
    near(lowest(from, to) - more, highest(from, to) + more, [&](std::uint32_t number) {
        const Triangle& t = triangles_[number];
        const Vec3 a = corners_[t.corner[0]];
        const float towards = -dot(way, t.out), over = dot(from - a, t.out);
        if (towards <= 0 || over < 0) {
            return;
        }
        const auto within = [&](Vec3 at) {
            for (std::size_t i = 0; i < 3; ++i) {
                const Vec3 c = corners_[t.corner[i]], side = cross(corners_[t.corner[(i + 1) % 3]] - c, t.out);
                if (dot(at - c, side) > no_seam * length(side)) {
                    return false;
                }
            }
            return true;
        };
        const float at_core = std::max(0.0f, (over - core) / towards), at_face = over / towards;
        if (at_core < first && (within(from + way * at_core) || (at_face <= 1 && within(from + way * at_face)))) {
            first = at_core;
            if (out != nullptr) {
                *out = t.out;
            }
        }
    });
    return first;
}

float Ground::stops_ball(Vec3 from, Vec3 way, float radius, Vec3* out) const {
    float first = 1;
    const Vec3 to = from + way, more{radius + kNoSeam, radius + kNoSeam, radius + kNoSeam};
    near(lowest(from, to) - more, highest(from, to) + more, [&](std::uint32_t number) {
        const Triangle& t = triangles_[number];
        const std::array at{corners_[t.corner[0]], corners_[t.corner[1]], corners_[t.corner[2]]};
        const float towards = -dot(way, t.out), over = dot(from - at[0], t.out);
        if (towards <= 0 || over < 0) {
            return;
        }
        // As long as it is farther than its radius from the plane, it touches nothing that lies in it: neither face nor edges, for which one takes roots.
        if (over - radius > towards * first + kNoSeam) {
            return;
        }
        if (const float face = (over - radius) / towards; face >= 0 && face < first) {
            const Vec3 touches = from + way * face - t.out * radius;
            bool within = true;
            for (std::size_t i = 0; i < 3; ++i) {
                within = within && dot(touches - at[i], cross(at[(i + 1) % 3] - at[i], t.out)) <= 0;
            }
            if (within) {  // then its edges are met later, if at all
                first = face;
                if (out != nullptr) {
                    *out = t.out;
                }
                return;
            }
        }
        for (std::size_t i = 0; i < 3; ++i) {
            const Vec3 half = (at[(i + 1) % 3] - at[i]) * 0.5f, middle = at[i] + half;
            if (const float edge = enters_rod(half, radius, from - middle, way); edge < first) {
                first = edge;
                if (out != nullptr) {
                    const Vec3 ball = from + way * edge - middle;
                    *out = unit(ball - half * std::clamp(dot(ball, half) / dot(half, half), -1.0f, 1.0f));
                }
            }
        }
    });
    return first;
}

}  // namespace engine::rigid

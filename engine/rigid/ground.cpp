#include "engine/rigid/ground.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <tuple>

#include "engine/rigid/capsule.hpp"
#include "engine/rigid/outline.hpp"

namespace engine::rigid {

namespace {

constexpr float kNone = -std::numeric_limits<float>::infinity();
constexpr std::uint32_t kLeaf = 4;     // triangles that a node keeps for itself
// The sine of the angle by which something may rise and still count as level. A box that lies along a ridge is always tilted by a hair, and with less
// than this no edge of the ridge held it. A ball touches in one point, whose direction is exact: with more than this each seam gave it a nudge.
constexpr float kLevel = 0.01f, kLevelToBall = 0.0001f;
constexpr float kCrossing = 0.001f;    // metres by which two edges may miss each other and still touch
constexpr float kSameWay = 0.9999f;    // cosine: pushes that lead so nearly one way are one
constexpr float kSamePoint = 0.001f;   // metres
constexpr float kDeeper = 0.005f;      // metres: being so much deeper is worth as much as lying at the corner and not in the middle
constexpr float kNoSeam = 0.0001f;     // metres that a triangle reaches over its edge, so that nothing slips through between two

float length(Vec3 v) { return std::sqrt(dot(v, v)); }
Vec3 lowest(Vec3 a, Vec3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
Vec3 highest(Vec3 a, Vec3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
bool meet(Vec3 low_a, Vec3 high_a, Vec3 low_b, Vec3 high_b) {
    return low_a.x <= high_b.x && low_b.x <= high_a.x && low_a.y <= high_b.y && low_b.y <= high_a.y && low_a.z <= high_b.z && low_b.z <= high_a.z;
}

// Adds a touch to those found so far. Triangles that lie side by side push the same way; of all their points a few carry the body: for
// each of `ways` the one that is farthest out that way, and deep. Of a box these are its diagonals, of a capsule both ends of its line. Without the second a crate on a ridge kept its four corners, which hung in the air, and lost the point that it
// lay on. Without the first it would wobble.
void add(std::vector<Touch>& out, std::size_t from, const Touch& t, std::span<const Vec3> ways) {
    Touch* same = nullptr;
    for (std::size_t i = from; i < out.size() && same == nullptr; ++i) {
        same = dot(out[i].away, t.away) > kSameWay ? &out[i] : nullptr;
    }
    if (same == nullptr) {
        out.push_back(t);
        return;
    }
    std::array<TouchPoint, 8> all;
    int count = same->count;
    std::copy_n(same->point.begin(), count, all.begin());
    for (int i = 0; i < t.count; ++i) {
        const TouchPoint& p = t.point[static_cast<std::size_t>(i)];
        const auto end = all.begin() + count;
        if (const auto there = std::find_if(all.begin(), end, [&](const TouchPoint& q) { return length(q.on_b - p.on_b) < kSamePoint; }); there == end) {
            all[static_cast<std::size_t>(count++)] = p;
        } else if (p.gap < there->gap) {
            there->gap = p.gap;
        }
    }
    if (static_cast<std::size_t>(count) > ways.size()) {
        for (std::size_t k = 0; k < ways.size(); ++k) {
            const float deeper = dot(ways[k], ways[k]) / kDeeper;
            const auto worth = [&](const TouchPoint& p) { return dot(p.on_b, ways[k]) - p.gap * deeper; };
            std::size_t best = k;
            for (std::size_t i = k + 1; i < static_cast<std::size_t>(count); ++i) {
                best = worth(all[i]) > worth(all[best]) ? i : best;
            }
            std::swap(all[k], all[best]);
        }
        count = static_cast<int>(ways.size());
    }
    same->count = count;
    std::copy_n(all.begin(), count, same->point.begin());
}

// The point of a triangle that is nearest to `p` (Ericson, "Real-Time Collision Detection", 5.1.5), and between which of its corners it lies: `two` is -1 on
// a corner, and both are within the triangle.
struct OnTriangle {
    Vec3 at;
    int one = -1, two = -1;
};
OnTriangle nearest_on_triangle(Vec3 a, Vec3 b, Vec3 c, Vec3 out, Vec3 p) {
    const Vec3 ab = b - a, ac = c - a, ap = p - a, bp = p - b, cp = p - c;
    const float d1 = dot(ab, ap), d2 = dot(ac, ap), d3 = dot(ab, bp), d4 = dot(ac, bp), d5 = dot(ab, cp), d6 = dot(ac, cp);
    if (d1 <= 0 && d2 <= 0) {
        return {a, 0};
    }
    if (d3 >= 0 && d4 <= d3) {
        return {b, 1};
    }
    if (d6 >= 0 && d5 <= d6) {
        return {c, 2};
    }
    if (d1 * d4 - d3 * d2 <= 0 && d1 >= 0 && d3 <= 0) {
        return {a + ab * (d1 / (d1 - d3)), 0, 1};
    }
    if (d5 * d2 - d1 * d6 <= 0 && d2 >= 0 && d6 <= 0) {
        return {a + ac * (d2 / (d2 - d6)), 0, 2};
    }
    if (d3 * d6 - d5 * d4 <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) {
        return {b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6))), 1, 2};
    }
    return {p - out * dot(out, ap)};
}

std::array<Vec3, 4> diagonals(Vec3 along, Vec3 across) { return {along + across, across - along, Vec3{} - along - across, along - across}; }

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

template <typename Action>
void Ground::near(Vec3 low, Vec3 high, const Action& action) const {
    if (nodes_.empty()) {
        return;
    }
    std::array<std::uint32_t, 64> open;  // each node halves what lies below it, so 64 are more than there can be
    std::size_t count = 0;
    open[count++] = 0;
    while (count > 0) {
        const Node& node = nodes_[open[--count]];
        if (!meet(node.low, node.high, low, high)) {
            continue;
        }
        if (node.count == 0) {
            open[count++] = node.first + 1;
            open[count++] = node.first;
            continue;
        }
        for (std::uint32_t i = node.first; i < node.first + node.count; ++i) {
            const auto& c = triangles_[i].corner;
            const Vec3 a = corners_[c[0]], b = corners_[c[1]], d = corners_[c[2]];
            if (meet(lowest(a, lowest(b, d)), highest(a, highest(b, d)), low, high)) {
                action(i);
            }
        }
    }
}

bool Ground::sticks_out(std::uint32_t corner, Vec3 away, float level) const {
    for (std::uint32_t i = neighbours_from_[corner]; i < neighbours_from_[corner + 1]; ++i) {
        const Vec3 to = corners_[neighbours_[i]] - corners_[corner];
        if (const float rise = dot(to, away); rise > 0 && rise > level * length(to)) {
            return false;
        }
    }
    return true;
}

bool Ground::sticks_out(std::uint32_t one, std::uint32_t two, Vec3 away, float level) const {
    const auto of = [&](std::uint32_t c) { return std::span(neighbours_).subspan(neighbours_from_[c], neighbours_from_[c + 1] - neighbours_from_[c]); };
    const std::span a = of(one), b = of(two);
    for (std::size_t i = 0, k = 0; i < a.size() && k < b.size();) {  // both are in order
        if (a[i] != b[k]) {
            a[i] < b[k] ? ++i : ++k;
            continue;
        }
        const Vec3 to = corners_[a[i]] - corners_[one];
        if (const float rise = dot(to, away); rise > 0 && rise > level * length(to)) {
            return false;
        }
        ++i, ++k;
    }
    return true;
}

bool Ground::may_push(const Triangle& t, int one, int two, Vec3 away) const {
    const auto name = [&](int i) { return t.corner[static_cast<std::size_t>(i)]; };
    return two < 0 ? sticks_out(name(one), away, kLevelToBall) : sticks_out(name(one), name(two), away, kLevelToBall);
}

Touch Ground::touch_ball(std::uint32_t number, float radius, Vec3 at, float reach) const {
    const Triangle& t = triangles_[number];
    const Vec3 a = corners_[t.corner[0]];
    const float over = dot(t.out, at - a);
    Touch result;
    if (over - radius > reach || over < -radius) {
        return result;  // too far, or under it
    }
    const OnTriangle near = nearest_on_triangle(a, corners_[t.corner[1]], corners_[t.corner[2]], t.out, at);
    float gap = over - radius;
    result.away = t.out;
    if (near.one >= 0) {
        const float far = length(at - near.at);
        gap = far - radius;
        if (gap > reach || over <= 0 || far < 1e-6f) {
            return result;
        }
        result.away = (at - near.at) * (1 / far);
        if (!may_push(t, near.one, near.two, result.away)) {
            return result;  // the surface goes on there, and its next triangle is responsible
        }
    }
    result.count = 1;
    const Vec3 point = at - result.away * (radius + gap / 2);
    result.point[0] = {point, point - at, gap, 0};
    return result;
}

// A capsule is asked by its line. Over the triangle both ends of the part that lies over it carry; else the two points that are nearest to each other.
Touch Ground::touch_capsule(std::uint32_t number, Vec3 line, float skin, Vec3 at, float reach) const {
    const Triangle& t = triangles_[number];
    const std::array<Vec3, 3> corner{corners_[t.corner[0]] - at, corners_[t.corner[1]] - at, corners_[t.corner[2]] - at};  // from the capsule's middle
    const float over = -dot(t.out, corner[0]), slant = dot(t.out, line);
    Touch result;
    if (over - std::abs(slant) - skin > reach || over < -skin) {
        return result;  // too far, or more than half of it is under it
    }
    // Which part of the line lies over the triangle?
    float from = -1, to = 1;
    for (std::size_t i = 0; i < 3; ++i) {
        const Vec3 side = cross(corner[(i + 1) % 3] - corner[i], t.out);
        const float by = dot(side, line), room = dot(side, corner[i]);
        if (std::abs(by) < 1e-9f) {
            to = room < 0 ? -2 : to;
        } else if (by > 0) {
            to = std::min(to, room / by);
        } else {
            from = std::max(from, room / by);
        }
    }
    const auto put = [&](Vec3 on_line, float gap, std::uint32_t name) {
        if (gap <= reach) {
            const Vec3 point = on_line - result.away * (skin + gap / 2);
            result.point[static_cast<std::size_t>(result.count++)] = {at + point, point, gap, number << 2 | name};
        }
    };
    const float first = over + slant * from, last = over + slant * to;
    const bool lies_over = from <= to, pierced = lies_over && std::min(first, last) < 0;
    float least = lies_over && !pierced ? std::min(first, last) : std::numeric_limits<float>::infinity();
    Vec3 between, on_line;
    int one = -1, two = -1;
    if (!pierced) {  // is one of its edges or corners nearer than its face?
        for (int i = 0; i < 3; ++i) {
            const Vec3 a = corner[static_cast<std::size_t>(i)], half = (corner[static_cast<std::size_t>((i + 1) % 3)] - a) * 0.5f;
            const Nearest n = nearest_of_lines(half, line, Vec3{} - (a + half));
            // Right beside a corner the edge and the corner are as near as each other. Then it is the edge: from the corner's side the edge seems to rise.
            const float far = length(n.between);
            const bool on_corner = std::abs(n.on_first) > 0.9999f, was_corner = one >= 0 && two < 0;
            if (far < least - 1e-5f || (was_corner && !on_corner && far < least + 1e-5f)) {
                least = far, between = n.between, on_line = line * n.on_second;
                one = n.on_first > 0.9999f ? (i + 1) % 3 : i;
                two = on_corner ? -1 : (i + 1) % 3;
            }
        }
        if (least - skin > reach) {
            return result;
        }
    }
    if (one < 0 || dot(between, t.out) > kSameWay * least) {
        result.away = t.out;
        if (lies_over) {
            put(line * from, first - skin, 1);
            if (to - from > 0.001f) {
                put(line * to, last - skin, 2);
            }
            if (one >= 0 && least < std::min(first, last) - 5e-4f) {  // just beside it
                put(on_line, least - skin, 0);
            }
            return result;
        }
    }
    if (least < 1e-6f || dot(between, t.out) <= 0) {
        return result;
    }
    result.away = between * (1 / least);
    if (may_push(t, one, two, result.away)) {
        put(on_line, least - skin, 0);
    }
    return result;
}

// As box_box() in touch.cpp: the direction with the least overlap leads out. The triangle is a face with one side, whose edges and corners push
// only where they stick out.
Touch Ground::touch_box(std::uint32_t number, const std::array<Vec3, 3>& axis, Vec3 half, Vec3 at, float reach) const {
    const Triangle& t = triangles_[number];
    const std::array<Vec3, 3> corner{corners_[t.corner[0]] - at, corners_[t.corner[1]] - at, corners_[t.corner[2]] - at};  // from the box's middle
    const auto wide = [&](Vec3 way) { return half.x * std::abs(dot(axis[0], way)) + half.y * std::abs(dot(axis[1], way)) + half.z * std::abs(dot(axis[2], way)); };
    Touch result;
    const float over = -dot(t.out, corner[0]), thick = wide(t.out);
    if (over - thick > reach || over < -thick) {
        return result;  // too far, or under it
    }
    // Which corners of the triangle lie farthest along `away`, and may it push that way there?
    const auto may = [&](Vec3 away) {
        if (dot(away, t.out) < kLevel) {
            return false;
        }
        const std::array<float, 3> along{dot(corner[0], away), dot(corner[1], away), dot(corner[2], away)};
        const float most = std::max({along[0], along[1], along[2]});
        std::array<std::uint32_t, 3> top{};
        std::size_t count = 0;
        for (std::size_t i = 0; i < 3; ++i) {
            if (along[i] > most - kSamePoint) {
                top[count++] = t.corner[i];
            }
        }
        return count == 3 || (count == 2 ? sticks_out(top[0], top[1], away, kLevel) : sticks_out(top[0], away, kLevel));
    };
    // The gap in the direction `way`, or in the opposite one if that is wider. Turns `way` towards the box.
    const auto gap_along = [&](Vec3& way) {
        const float a = dot(corner[0], way), b = dot(corner[1], way), c = dot(corner[2], way), size = wide(way);
        const float ahead = -size - std::max({a, b, c}), behind = std::min({a, b, c}) - size;
        if (behind > ahead) {
            way = Vec3{} - way;
            return behind;
        }
        return ahead;
    };
    // Where the edge from corner i and the box's edge along axis j, which lies nearest to it along `way`, meet. Not every direction may be used, so the best
    // of the others can belong to two edges that pass each other: false then.
    const auto meet_at = [&](std::size_t i, std::size_t j, Vec3 way, float gap, Vec3& point) {
        Vec3 on_box;
        for (std::size_t k = 0; k < 3; ++k) {
            if (k != j) {
                on_box = on_box + axis[k] * (dot(axis[k], way) > 0 ? -part(half, k) : part(half, k));
            }
        }
        const Vec3 whole = corner[(i + 1) % 3] - corner[i], ea = unit(whole), eb = axis[j], between = on_box - corner[i];
        const float cosine = dot(ea, eb), by = 1 / (1 - cosine * cosine), da = dot(ea, between), db = dot(eb, between), h = part(half, j);
        const Vec3 pa = corner[i] + ea * std::clamp((da - cosine * db) * by, 0.0f, length(whole)), pb = on_box + eb * std::clamp((cosine * da - db) * by, -h, h);
        point = (pa + pb) * 0.5f;
        return length(pb - pa - way * gap) < kCrossing;
    };
    constexpr float kStay = 0.001f, kFaceIsBetter = 0.004f;  // as in touch.cpp
    float best = over - thick, best_edge = kNone;
    int face = -1;  // of the box; -1: the triangle itself
    std::size_t edge = 0, edge_of_box = 0;
    Vec3 away = t.out, edge_away, edge_point, crossing;
    for (std::size_t i = 0; i < 3; ++i) {
        Vec3 way = axis[i];
        const float gap = gap_along(way);
        if (gap > reach) {
            return result;
        }
        if (!may(way)) {
            if (gap > 0) {
                return result;  // beside it: the next triangle is responsible
            }
        } else if (gap > best + kStay) {
            best = gap, face = static_cast<int>(i), away = way;
        }
    }
    for (std::size_t i = 0; i < 3; ++i) {
        const Vec3 along = unit(corner[(i + 1) % 3] - corner[i]);
        for (std::size_t j = 0; j < 3; ++j) {
            Vec3 way = cross(along, axis[j]);
            const float squared = dot(way, way);
            if (squared < 1e-4f) {
                continue;  // side by side: the faces say it all
            }
            way = way * (1 / std::sqrt(squared));
            const float gap = gap_along(way);
            if (gap > reach) {
                return result;
            }
            if (!may(way)) {
                if (gap > 0) {
                    return result;
                }
            } else if (gap > best_edge && meet_at(i, j, way, gap, crossing)) {
                best_edge = gap, edge_point = crossing, edge = i, edge_of_box = j, edge_away = way;
            }
        }
    }
    const auto put = [&](Vec3 from_middle, float gap, std::uint32_t name) {
        result.point[static_cast<std::size_t>(result.count++)] = {at + from_middle, from_middle, gap, name};
    };
    if (best_edge > best + kFaceIsBetter) {
        result.away = edge_away;
        put(edge_point, best_edge, 1u << 31 | number << 4 | static_cast<std::uint32_t>(edge << 2 | edge_of_box));
        return result;
    }
    result.away = away;
    Outline outline;
    std::uint8_t line = 4;
    std::size_t k = 0;  // the box's axis that looks most along `away`
    for (std::size_t i = 1; i < 3; ++i) {
        k = std::abs(dot(axis[i], away)) > std::abs(dot(axis[k], away)) ? i : k;
    }
    const std::size_t u = (k + 1) % 3, v = (k + 2) % 3;
    const Vec3 du = axis[u] * part(half, u), dv = axis[v] * part(half, v);
    float level = 0;
    if (face < 0) {  // the box's face over the triangle
        const Vec3 middle = axis[k] * (dot(axis[k], away) > 0 ? -part(half, k) : part(half, k));
        outline.count = 4;
        outline.corner[0] = {middle + du + dv, 3, 0};
        outline.corner[1] = {middle - du + dv, 0, 1};
        outline.corner[2] = {middle - du - dv, 1, 2};
        outline.corner[3] = {middle + du - dv, 2, 3};
        for (std::size_t i = 0; i < 3; ++i) {
            const Vec3 side = unit(cross(corner[(i + 1) % 3] - corner[i], t.out));
            outline = cut(outline, side, dot(side, corner[i]), line++);
        }
        level = dot(away, corner[0]);
    } else {  // the triangle over the box's face
        outline.count = 3;
        for (std::uint8_t i = 0; i < 3; ++i) {
            outline.corner[i] = {corner[i], static_cast<std::uint8_t>((i + 2) % 3), i};
        }
        for (const std::size_t side : {u, v}) {
            outline = cut(outline, axis[side], part(half, side), line++);
            outline = cut(outline, Vec3{} - axis[side], part(half, side), line++);
        }
        level = -part(half, k);
    }
    std::array<TouchPoint, 8> found;
    int count = 0;
    for (int i = 0; i < outline.count; ++i) {
        const Corner& c = outline.corner[static_cast<std::size_t>(i)];
        const float gap = face < 0 ? dot(away, c.at) - level : level - dot(away, c.at);
        if (gap <= reach) {
            const Vec3 point = c.at + away * (face < 0 ? -gap / 2 : gap / 2);  // halfway between the two surfaces
            // A corner of the box keeps its name from triangle to triangle.
            const std::uint32_t own = face < 0 && c.in < 4 && c.out < 4 ? 0 : number + 1;
            found[static_cast<std::size_t>(count++)] = {at + point, point, gap, own << 8 | static_cast<std::uint32_t>(c.in) << 4 | c.out};
        }
    }
    std::vector<Touch> one;
    const auto first = std::min(count, 4);
    result.count = first;
    std::copy_n(found.begin(), first, result.point.begin());
    if (count > 4) {
        one.push_back(result);
        Touch rest{.away = away, .count = count - 4, .point = {}};
        std::copy_n(found.begin() + 4, count - 4, rest.point.begin());
        add(one, 0, rest, diagonals(axis[u], axis[v]));
        return one.front();
    }
    return result;
}

void Ground::touch(const Solid& body, Quat turn, Vec3 at, float reach, std::vector<Touch>& out) const {
    const std::size_t from = out.size();
    if (body.shape == Shape::ball) {
        const float r = body.half.x + reach;
        near(at - Vec3{r, r, r}, at + Vec3{r, r, r}, [&](std::uint32_t i) {
            if (const Touch t = touch_ball(i, body.half.x, at, reach); t.count > 0) {
                add(out, from, t, diagonals({1, 0, 0}, {0, 0, 1}));
            }
        });
        return;
    }
    const Mat3 m = matrix(turn);
    const std::array<Vec3, 3> axis = flipped(m).row;
    if (body.shape == Shape::capsule) {
        const Vec3 line = axis[1] * body.half.y;
        const float more = body.half.x + reach;
        const Vec3 wide{std::abs(line.x) + more, std::abs(line.y) + more, std::abs(line.z) + more};
        const std::array<Vec3, 2> ends{axis[1] * more, axis[1] * -more};
        near(at - wide, at + wide, [&](std::uint32_t i) {
            if (const Touch t = touch_capsule(i, line, body.half.x, at, reach); t.count > 0) {
                add(out, from, t, ends);
            }
        });
        return;
    }
    const auto across = [&](Vec3 row) { return std::abs(row.x) * body.half.x + std::abs(row.y) * body.half.y + std::abs(row.z) * body.half.z + reach; };
    const Vec3 wide{across(m.row[0]), across(m.row[1]), across(m.row[2])};
    near(at - wide, at + wide, [&](std::uint32_t i) {
        if (const Touch t = touch_box(i, axis, body.half, at, reach); t.count > 0) {
            // Along the two sides of the box that lie flattest on it.
            std::size_t k = 0;
            for (std::size_t j = 1; j < 3; ++j) {
                k = std::abs(dot(axis[j], t.away)) > std::abs(dot(axis[k], t.away)) ? j : k;
            }
            add(out, from, t, diagonals(axis[(k + 1) % 3] * part(body.half, (k + 1) % 3), axis[(k + 2) % 3] * part(body.half, (k + 2) % 3)));
        }
    });
}

float Ground::stops(Vec3 from, Vec3 way, float core) const {
    float first = 1;
    const Vec3 to = from + way, more{core + kNoSeam, core + kNoSeam, core + kNoSeam};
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
                if (dot(at - c, side) > kNoSeam * length(side)) {
                    return false;
                }
            }
            return true;
        };
        const float at_core = std::max(0.0f, (over - core) / towards), at_face = over / towards;
        if (at_core < first && (within(from + way * at_core) || (at_face <= 1 && within(from + way * at_face)))) {
            first = at_core;
        }
    });
    return first;
}

}  // namespace engine::rigid

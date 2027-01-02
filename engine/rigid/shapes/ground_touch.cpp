// Where a body touches ground of triangles: first each kind of body against one triangle, at the end all that is near taken together.
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <span>

#include "engine/rigid/shapes/capsule.hpp"
#include "engine/rigid/shapes/ground_search.hpp"
#include "engine/rigid/shapes/outline.hpp"

namespace engine::rigid {

namespace {

constexpr float kNone = -std::numeric_limits<float>::infinity();
// The sine of the angle by which something may rise and still count as level. A box that lies along a ridge is always tilted by a hair, and with less
// than this no edge of the ridge held it. A ball touches in one point, whose direction is exact: with more than this each seam gave it a nudge.
constexpr float kLevel = 0.01f, kLevelToBall = 0.0001f;
// Lengths for bodies of a metre, see Fine.
constexpr float kCrossing = 0.001f;    // metres by which two edges may miss each other and still touch
constexpr float kSameWay = 0.9999f;    // cosine: pushes that lead so nearly one way are one
constexpr float kSamePoint = 0.001f;   // metres
constexpr float kDeeper = 0.005f;      // metres: being so much deeper is worth as much as lying at the corner and not in the middle

// Adds a touch to those found so far. Triangles that lie side by side push the same way; of all their points a few carry the body: for
// each of `ways` the one that is farthest out that way, and deep. Of a box these are its diagonals, of a capsule both ends of its line.
// Were it only far out, a crate on a ridge would keep its four corners, which hang in the air, and lose the point that it lies on. Were it
// only deep, it would wobble.
void add(std::vector<Touch>& out, std::size_t from, const Touch& t, std::span<const Vec3> ways, Fine fine) {
    Touch* same = nullptr;
    for (std::size_t i = from; i < out.size() && same == nullptr; ++i) {
        same = dot(out[i].away, t.away) > kSameWay ? &out[i] : nullptr;
    }
    if (same == nullptr) {
        out.push_back(t);
        return;
    }
    same->full |= t.full;
    std::array<TouchPoint, 8> all;
    int count = same->count;
    const float same_point = fine.of(kSamePoint);
    std::copy_n(same->point.begin(), count, all.begin());
    for (int i = 0; i < t.count; ++i) {
        const TouchPoint& p = t.point[static_cast<std::size_t>(i)];
        const auto end = all.begin() + count;
        if (const auto there = std::find_if(all.begin(), end, [&](const TouchPoint& q) { return length(q.on_b - p.on_b) < same_point; }); there == end) {
            all[static_cast<std::size_t>(count++)] = p;
        } else if (p.gap < there->gap) {
            there->gap = p.gap;
        }
    }
    if (static_cast<std::size_t>(count) > ways.size()) {
        for (std::size_t k = 0; k < ways.size(); ++k) {
            const float deeper = dot(ways[k], ways[k]) / fine.of(kDeeper);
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

Touch Ground::touch_ball(std::uint32_t number, float radius, Vec3 at, float reach, Fine fine) const {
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
        if (gap > reach || over <= 0 || far < 1e-6f * fine.by) {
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
Touch Ground::touch_capsule(std::uint32_t number, Vec3 line, float skin, Vec3 at, float reach, Fine fine) const {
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
        if (std::abs(by) < 1e-9f * fine.by * fine.by) {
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
            if (far < least - 1e-5f * fine.by || (was_corner && !on_corner && far < least + 1e-5f * fine.by)) {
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
            if (one >= 0 && least < std::min(first, last) - fine.of(5e-4f)) {  // just beside it
                put(on_line, least - skin, 0);
            }
            return result;
        }
    }
    if (least < 1e-6f * fine.by || dot(between, t.out) <= 0) {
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
Touch Ground::touch_box(std::uint32_t number, const std::array<Vec3, 3>& axis, Vec3 half, Vec3 at, float reach, Fine fine) const {
    const Triangle& t = triangles_[number];
    const std::array<Vec3, 3> corner{corners_[t.corner[0]] - at, corners_[t.corner[1]] - at, corners_[t.corner[2]] - at};  // from the box's middle
    const auto wide = [&](Vec3 way) { return half.x * std::abs(dot(axis[0], way)) + half.y * std::abs(dot(axis[1], way)) + half.z * std::abs(dot(axis[2], way)); };
    Touch result;
    const float over = -dot(t.out, corner[0]), thick = wide(t.out);
    if (over - thick > reach || over < -thick) {
        return result;  // too far, or under it
    }
    // Which corners of the triangle lie farthest along `away`, and may it push that way there?
    const float same_point = fine.of(kSamePoint), crossing_by = fine.of(kCrossing);
    const auto may = [&](Vec3 away) {
        if (dot(away, t.out) < kLevel) {
            return false;
        }
        const std::array<float, 3> along{dot(corner[0], away), dot(corner[1], away), dot(corner[2], away)};
        const float most = std::max({along[0], along[1], along[2]});
        std::array<std::uint32_t, 3> top{};
        std::size_t count = 0;
        for (std::size_t i = 0; i < 3; ++i) {
            if (along[i] > most - same_point) {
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
        return length(pb - pa - way * gap) < crossing_by;
    };
    const float stay = fine.of(0.001f), face_is_better = fine.of(0.004f);  // as in touch.cpp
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
        } else if (gap > best + stay) {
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
    if (best_edge > best + face_is_better) {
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
    result.full = outline.full;
    std::vector<Touch> one;
    const auto first = std::min(count, 4);
    result.count = first;
    std::copy_n(found.begin(), first, result.point.begin());
    if (count > 4) {
        one.push_back(result);
        Touch rest{.away = away, .count = count - 4, .point = {}, .full = outline.full};
        std::copy_n(found.begin() + 4, count - 4, rest.point.begin());
        add(one, 0, rest, diagonals(axis[u] * fine.by, axis[v] * fine.by), fine);
        return one.front();
    }
    return result;
}

void Ground::touch(const Solid& body, Quat turn, Vec3 at, float reach, std::vector<Touch>& out, Fine fine) const {
    const std::size_t from = out.size();
    if (body.shape == Shape::ball) {
        const float r = body.half.x + reach;
        near(at - Vec3{r, r, r}, at + Vec3{r, r, r}, [&](std::uint32_t i) {
            if (const Touch t = touch_ball(i, body.half.x, at, reach, fine); t.count > 0) {
                add(out, from, t, diagonals({fine.by, 0, 0}, {0, 0, fine.by}), fine);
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
            if (const Touch t = touch_capsule(i, line, body.half.x, at, reach, fine); t.count > 0) {
                add(out, from, t, ends, fine);
            }
        });
        return;
    }
    const auto across = [&](Vec3 row) { return std::abs(row.x) * body.half.x + std::abs(row.y) * body.half.y + std::abs(row.z) * body.half.z + reach; };
    const Vec3 wide{across(m.row[0]), across(m.row[1]), across(m.row[2])};
    near(at - wide, at + wide, [&](std::uint32_t i) {
        if (const Touch t = touch_box(i, axis, body.half, at, reach, fine); t.count > 0) {
            // Along the two sides of the box that lie flattest on it.
            std::size_t k = 0;
            for (std::size_t j = 1; j < 3; ++j) {
                k = std::abs(dot(axis[j], t.away)) > std::abs(dot(axis[k], t.away)) ? j : k;
            }
            add(out, from, t, diagonals(axis[(k + 1) % 3] * part(body.half, (k + 1) % 3), axis[(k + 2) % 3] * part(body.half, (k + 2) % 3)), fine);
        }
    });
}

}  // namespace engine::rigid

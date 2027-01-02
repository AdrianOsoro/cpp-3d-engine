// The nearest place on a hull lies in a face that looks towards whoever asks, or on an edge of one. There are so few of those that all are tried: that is exact,
// ends after a known number of steps and needs no search that comes nearer and nearer, as GJK is.
#include "engine/rigid/shapes/hull_near.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

#include "engine/rigid/shapes/capsule.hpp"
#include "engine/rigid/shapes/hull_touch.hpp"
#include "engine/rigid/shapes/ray.hpp"

namespace engine::rigid {

namespace {

constexpr float kNothing = 1e-6f;     // metres: no direction can be told from less. These lengths are for bodies of a metre, see Fine
constexpr float kUnsure = 1e-5f;      // of the hull's size: what rounding leaves of the direction from so near is off by a 100th, and a face knows its own better
constexpr float kNearer = 5e-4f;      // metres
constexpr float kLiesFlat = 0.9999f;  // cosine: so nearly along a face, both ends of a capsule's line carry

std::size_t at(int i) { return static_cast<std::size_t>(i); }

// For each face `one` * x + `two` * |y|, less its limit, where x and y are how far the two lead along it.
using Above = std::array<float, Hull::kRowOfFaces>;
void above_faces(const Hull& h, Vec3 point, Vec3 line, Above& above) {
    const auto f = h.face_rows();
    for (std::size_t i = 0; i < above.size(); ++i) {
        above[i] = f[0][i] * point.x + f[1][i] * point.y + f[2][i] * point.z - std::abs(f[0][i] * line.x + f[1][i] * line.y + f[2][i] * line.z) - f[3][i];
    }
}
int highest_of(const Hull& h, const Above& above) { return static_cast<int>(std::ranges::max_element(above.begin(), above.begin() + h.faces()) - above.begin()); }

// Whether a place, looked at from straight above, lies over the face.
bool is_over(const Hull& h, int face, Vec3 p) {
    const auto round = h.round(face);
    Vec3 from = h.corner(round.back());
    return std::ranges::all_of(round, [&](std::uint8_t c) {
        const Vec3 to = h.corner(c);
        const bool in = dot(cross(to - from, p - from), h.out(face)) >= 0;
        from = to;
        return in;
    });
}

Vec3 nearest_on_edge(const Hull& h, Hull::Edge e, Vec3 p) {
    const Vec3 a = h.corner(e.from), way = h.corner(e.to) - a;
    const float squared = dot(way, way);
    return squared > 0 ? a + way * std::clamp(dot(p - a, way) / squared, 0.0f, 1.0f) : a;
}

NearHull nearest_on(const Hull& h, Vec3 p, const Above& above) {
    const int highest = highest_of(h, above);
    const float over = above[at(highest)];
    NearHull best{p - h.out(highest) * over, h.out(highest), over};
    if (over <= 0 || is_over(h, highest, p)) {
        return best;
    }
    float least = std::numeric_limits<float>::infinity();
    for (int f = 0; f < h.faces(); ++f) {
        if (above[at(f)] <= 0) {
            continue;
        }
        if (is_over(h, f, p)) {
            return {p - h.out(f) * above[at(f)], h.out(f), above[at(f)]};
        }
        for (const std::uint8_t e : h.round_edges(f)) {
            const Vec3 near = nearest_on_edge(h, h.edge(e), p), off = p - near;
            if (const float squared = dot(off, off); squared < least) {
                least = squared, best.at = near;
            }
        }
    }
    best.far = std::sqrt(least);
    if (best.far > kUnsure * h.reach()) {
        best.out = (p - best.at) * (1 / best.far);
    }
    return best;
}

struct Inside {  // the part of a way that lies within all faces
    float from = -std::numeric_limits<float>::infinity(), to = std::numeric_limits<float>::infinity();
    int first = -1;  // the face through which it comes in
};
Inside inside_of(const Hull& h, Vec3 from, Vec3 way, float thicker) {
    Inside in;
    for (int f = 0; f < h.faces(); ++f) {
        const float above = dot(h.out(f), from) - h.limit(f) - thicker, by = dot(h.out(f), way);
        if (by == 0) {
            in.to = above > 0 ? -std::numeric_limits<float>::infinity() : in.to;
        } else if (const float when = -above / by; by > 0) {
            in.to = std::min(in.to, when);
        } else if (when > in.from) {
            in.from = when, in.first = f;
        }
    }
    return in;
}

}  // namespace

NearHull nearest_on(const Hull& hull, Vec3 point) {
    Above above;
    above_faces(hull, point, {}, above);
    return nearest_on(hull, point, above);
}

float enters_hull(const Hull& hull, Vec3 from, Vec3 way, float thicker, Vec3* out) {
    const Inside in = inside_of(hull, from, way, thicker);
    if (in.first < 0 || in.from < 0 || in.from > in.to || in.from >= 1) {  // it begins inside or behind, or passes
        return 1;
    }
    if (out != nullptr) {
        *out = hull.out(in.first);
    }
    return in.from;
}

float ball_enters_hull(const Hull& hull, Vec3 from, Vec3 way, float radius, Vec3* out) {
    // Most miss already the hull that stands out by the radius everywhere, also at its edges.
    if (const Inside in = inside_of(hull, from, way, radius); in.from > in.to || in.from >= 1 || in.to <= 0 || nearest_on(hull, from).far <= radius) {
        return 1;
    }
    float first = 1;
    for (int f = 0; f < hull.faces(); ++f) {
        const float by = dot(hull.out(f), way), when = by < 0 ? (hull.limit(f) + radius - dot(hull.out(f), from)) / by : -1;
        if (when >= 0 && when < first && is_over(hull, f, from + way * when)) {
            first = when;
        }
    }
    for (int i = 0; i < hull.edges(); ++i) {
        const Hull::Edge e = hull.edge(i);
        const Vec3 half = (hull.corner(e.to) - hull.corner(e.from)) * 0.5f;
        first = std::min(first, enters_rod(half, radius, from - hull.corner(e.from) - half, way));
    }
    if (out != nullptr && first < 1) {
        *out = nearest_on(hull, from + way * first).out;
    }
    return first;
}

Touch touch_hull_ball(const Hull& hull, Quat turn, float radius, Vec3 offset, float reach, Fine /*fine*/) {
    Touch result;
    const Vec3 p = turned(back(turn), offset);
    Above above;
    above_faces(hull, p, {}, above);
    if (above[at(highest_of(hull, above))] - radius > reach) {
        return result;
    }
    const NearHull near = nearest_on(hull, p, above);
    const float gap = near.far - radius;
    if (gap > reach) {
        return result;
    }
    result.away = turned(turn, near.out);
    result.count = 1;
    const Vec3 on = offset - result.away * (radius + gap / 2);
    result.point[0] = {on, on - offset, gap, 0};
    return result;
}

Touch touch_hull_capsule(const Hull& hull, Quat turn, Vec3 world_line, float skin, Vec3 offset, float reach, Fine fine) {
    Touch result;
    const Vec3 middle = turned(back(turn), offset), line = turned(back(turn), world_line);
    Above above;
    above_faces(hull, middle, line, above);
    const int highest = highest_of(hull, above);
    if (above[at(highest)] - skin > reach) {
        return result;
    }
    const Inside in = inside_of(hull, middle, line, 0);
    Vec3 away = hull.out(highest);
    float on = dot(away, line) > 0 ? -1.0f : 1.0f;  // where on the line it is nearest, or deepest
    bool in_it = std::max(in.from, -1.0f) <= std::min(in.to, 1.0f);
    if (!in_it) {  // the line passes the hull: with an end, or with an edge that looks towards it
        float far = std::numeric_limits<float>::infinity();
        for (const float end : {-1.0f, 1.0f}) {
            if (const NearHull near = nearest_on(hull, middle + line * end); near.far < far) {
                far = near.far, away = near.out, on = end;
            }
        }
        for (int i = 0; i < hull.edges(); ++i) {
            const Hull::Edge e = hull.edge(i);
            if (above[e.left] + 2 * std::abs(dot(hull.out(e.left), line)) <= 0 && above[e.right] + 2 * std::abs(dot(hull.out(e.right), line)) <= 0) {
                continue;
            }
            const Vec3 half = (hull.corner(e.to) - hull.corner(e.from)) * 0.5f;
            const Nearest n = nearest_of_lines(half, line, middle - hull.corner(e.from) - half);
            if (const float is = std::sqrt(dot(n.between, n.between)); is < far - kNothing * fine.by) {
                far = is, on = n.on_second;
                away = is > 0 ? n.between * (1 / is) : away;
            }
        }
        if (far - skin > reach) {
            return result;
        }
        in_it = far <= kUnsure * hull.reach();
    }
    if (in_it) {  // the line itself is in the hull: out through a face or across an edge, whichever is the shortest way
        // Or it only touches it: then it is no distance that says in which direction, but the same question, whose answer is a way out of no length.
        float most = above[at(highest)];
        away = hull.out(highest), on = dot(away, line) > 0 ? -1.0f : 1.0f;
        for (int i = 0; i < hull.edges(); ++i) {
            const Hull::Edge e = hull.edge(i);
            const Vec3 left = hull.out(e.left), right = hull.out(e.right);
            if (dot(left, line) * dot(right, line) >= 0) {
                continue;  // nothing between its two faces looks straight across the line
            }
            const Vec3 half = (hull.corner(e.to) - hull.corner(e.from)) * 0.5f, across = cross(half, line);
            if (!(dot(across, across) > 1e-4f * dot(half, half) * dot(line, line))) {
                continue;
            }
            const Vec3 out = unit(across) * (dot(across, left + right) < 0 ? -1.0f : 1.0f);
            if (const float gap = dot(out, middle - hull.corner(e.from)) - fine.of(0.004f); gap > most) {  // as with two hulls, a face is better by so much
                most = gap, away = out, on = nearest_of_lines(half, line, middle - hull.corner(e.from) - half).on_second;
            }
        }
    }
    result.away = turned(turn, away);
    float wide = -std::numeric_limits<float>::infinity();
    for (int i = 0; i < hull.corners(); ++i) {
        wide = std::max(wide, dot(hull.corner(i), away));
    }
    const auto put = [&](float where, std::uint32_t name) {
        const Vec3 p = middle + line * where;
        if (const float gap = dot(p, away) - wide - skin; gap <= reach) {
            const Vec3 to = turned(turn, p - away * (skin + gap / 2));
            result.point[at(result.count++)] = {to, to - offset, gap, name};
        }
    };
    int under = 0;
    for (int f = 1; f < hull.faces(); ++f) {
        under = dot(hull.out(f), away) > dot(hull.out(under), away) ? f : under;
    }
    if (dot(hull.out(under), away) >= kLiesFlat) {  // over a face: both ends of that part of the line that lies over it
        const auto round = hull.round(under);
        float from = -1, to = 1;
        for (std::size_t i = 0; i < round.size(); ++i) {
            const Vec3 a = hull.corner(round[i]), side = cross(hull.corner(round[i + 1 == round.size() ? 0 : i + 1]) - a, hull.out(under));
            const float over = dot(side, middle - a), by = dot(side, line);
            if (std::abs(by) <= kNothing * length(side) * fine.by) {
                to = over > 0 ? -2 : to;
            } else {
                (by > 0 ? to : from) = by > 0 ? std::min(to, -over / by) : std::max(from, -over / by);
            }
        }
        if (from <= to) {
            put(from, 1);
            put(to, 2);
        }
    }
    // Just beside a face the nearest point is on its edge, and not over it.
    const float nearest = dot(middle + line * on, away) - wide - skin;
    if (std::all_of(result.point.begin(), result.point.begin() + result.count, [&](const TouchPoint& p) { return nearest < p.gap - fine.of(kNearer); })) {
        put(on, 0);
    }
    return result;
}

}  // namespace engine::rigid

// Two hulls are apart if and only if some direction has a gap: that of a face of either, or one across an edge of each ("separating axes", Gottschalk 1996).
// If none has, the least overlap says which way is out. Of the pairs of edges, 8000 for two hulls of 32 corners, only those count whose arcs cross on the ball
// of all directions (Gregorius, "The Separating Axis Test between Convex Polyhedra", GDC 2013): some dozens. A box is a hull here as well.
//
// Everything is asked as `a` sees it. Loops that run to kLanes are written so that the compiler makes one step of eight of them.
#include "engine/rigid/shapes/hull_touch.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

#include "engine/rigid/shapes/capsule.hpp"
#include "engine/rigid/shapes/hull.hpp"
#include "engine/rigid/shapes/keep_four.hpp"
#include "engine/rigid/shapes/outline.hpp"

namespace engine::rigid {

namespace {

constexpr std::size_t kLanes = 8;
constexpr float kNone = -std::numeric_limits<float>::infinity();
constexpr std::size_t at(int i) { return static_cast<std::size_t>(i); }
std::size_t rows(int count) { return (at(count) + kLanes - 1) / kLanes * kLanes; }

struct Three {  // rows of x, y and z
    const float *x, *y, *z;
    Vec3 of(std::size_t i) const { return {x[i], y[i], z[i]}; }
};
template <std::size_t N>
struct Room {
    alignas(32) std::array<float, N> x, y, z;
    void put(std::size_t i, Vec3 v) { x[i] = v.x, y[i] = v.y, z[i] = v.z; }
    Three all() const { return {x.data(), y.data(), z.data()}; }
};

// A hull as `a` sees it. Its own numbers if it is `a`, else turned ones.
struct Side {
    const Hull* how;  // which edges and faces belong together
    Three corner, out;
    const float* limit;
    float inside;  // the radius of the ball round its middle that it holds
};
struct TurnedSide {
    Room<Hull::kRowOfCorners> corner;
    Room<Hull::kRowOfFaces> out;
    alignas(32) std::array<float, Hull::kRowOfFaces> limit;
};
constexpr std::size_t kRowOfEdges = (Hull::kMostEdges + kLanes - 1) / kLanes * kLanes;
// Once for each pair: what the sieve asks of an edge lies side by side, and not behind three numbers.
struct Edges {
    int count = 0;
    std::array<std::uint8_t, kRowOfEdges> name;  // its number in the hull
    Room<kRowOfEdges> left, right, along;  // the directions of its two faces, and its own, of length 1: left x right leads along it
};

const Hull& cube() {
    static const Hull one(std::vector<Vec3>{{-1, -1, -1}, {1, -1, -1}, {-1, 1, -1}, {1, 1, -1}, {-1, -1, 1}, {1, -1, 1}, {-1, 1, 1}, {1, 1, 1}});
    return one;
}

Side as_it_is(const Hull& h) {
    const auto c = h.corner_rows();
    const auto f = h.face_rows();
    return {&h, {c[0].data(), c[1].data(), c[2].data()}, {f[0].data(), f[1].data(), f[2].data()}, f[3].data(), std::ranges::min(f[3])};
}
Side stretched(Vec3 half, TurnedSide& room) {
    const Hull& h = cube();
    for (std::size_t i = 0; i < rows(h.corners()); ++i) {
        const auto c = h.corner_rows();
        room.corner.put(i, {c[0][i] * half.x, c[1][i] * half.y, c[2][i] * half.z});
    }
    for (std::size_t i = 0; i < rows(h.faces()); ++i) {
        const auto f = h.face_rows();
        room.out.put(i, {f[0][i], f[1][i], f[2][i]});
        room.limit[i] = std::abs(f[0][i]) * half.x + std::abs(f[1][i]) * half.y + std::abs(f[2][i]) * half.z;
    }
    return {&h, room.corner.all(), room.out.all(), room.limit.data(), std::min({half.x, half.y, half.z})};
}
void turn_rows(const Mat3& m, Vec3 shift, const Three& from, std::size_t count, float* x, float* y, float* z) {
    for (std::size_t i = 0; i < count; i += kLanes) {
        for (std::size_t k = i; k < i + kLanes; ++k) {
            const float vx = from.x[k], vy = from.y[k], vz = from.z[k];
            x[k] = m.row[0].x * vx + m.row[0].y * vy + m.row[0].z * vz + shift.x;
            y[k] = m.row[1].x * vx + m.row[1].y * vy + m.row[1].z * vz + shift.y;
            z[k] = m.row[2].x * vx + m.row[2].y * vy + m.row[2].z * vz + shift.z;
        }
    }
}
Side turned_side(const Hull& h, const Mat3& m, Vec3 shift, TurnedSide& room) {
    const Side is = as_it_is(h);
    turn_rows(m, shift, is.corner, rows(h.corners()), room.corner.x.data(), room.corner.y.data(), room.corner.z.data());
    turn_rows(m, {}, is.out, rows(h.faces()), room.out.x.data(), room.out.y.data(), room.out.z.data());
    for (std::size_t i = 0; i < rows(h.faces()); ++i) {
        room.limit[i] = is.limit[i] + room.out.x[i] * shift.x + room.out.y[i] * shift.y + room.out.z[i] * shift.z;
    }
    return {&h, room.corner.all(), room.out.all(), room.limit.data(), is.inside};
}
// Most edges can be left out. Each solid holds a ball round its middle, so along a direction there is no more room between the two than their middles are apart along
// it, less both radii. An edge is asked about directions between those of its two faces, and there the way to the other middle is at most `to_other` along the better
// one of the two, by the cosine of half the angle between them. It has to be more than `least`.
void unpack(const Side& s, Vec3 to_other, float least, Edges& e) {
    for (int i = 0; i < s.how->edges(); ++i) {
        const Hull::Edge one = s.how->edge(i);
        const Vec3 left = s.out.of(one.left), right = s.out.of(one.right), both = left + right;
        if (least >= 0 && std::max(dot(left, to_other), dot(right, to_other)) <= least * 0.5f * std::sqrt(dot(both, both))) {
            continue;
        }
        const Vec3 way = s.corner.of(one.to) - s.corner.of(one.from);
        const float is = length(way);
        const std::size_t k = at(e.count++);
        e.name[k] = static_cast<std::uint8_t>(i);
        e.left.put(k, left), e.right.put(k, right);
        e.along.put(k, is > 0 ? way * (1 / is) : Vec3{});  // one without length crosses nobody
    }
    for (std::size_t k = at(e.count); k < rows(e.count); ++k) {
        e.left.put(k, {}), e.right.put(k, {}), e.along.put(k, {});
    }
}

// How far the nearest corner of the other one is above each face.
bool all_gaps(const Side& flat, const Side& other, float reach, std::array<float, Hull::kRowOfFaces>& gaps) {
    const std::size_t corners = rows(other.how->corners());
    for (std::size_t f = 0; f < at(flat.how->faces()); ++f) {
        const float nx = flat.out.x[f], ny = flat.out.y[f], nz = flat.out.z[f];
        std::array<float, kLanes> low;
        low.fill(std::numeric_limits<float>::infinity());
        for (std::size_t i = 0; i < corners; i += kLanes) {
            for (std::size_t k = 0; k < kLanes; ++k) {
                const float high = nx * other.corner.x[i + k] + ny * other.corner.y[i + k] + nz * other.corner.z[i + k];
                low[k] = high < low[k] ? high : low[k];
            }
        }
        gaps[f] = std::ranges::min(low) - flat.limit[f];
        if (gaps[f] > reach) {
            return false;
        }
    }
    return true;
}

struct Cut {
    Vec3 at;
    std::uint8_t in = 0, out = 0;  // the two lines that meet in it: below 64 edges of its own face, from there on those of the other one
};
constexpr std::size_t kMostCuts = 2 * at(Hull::kMostCorners);  // a face of n corners that is cut m times has n + m at most: there is always room
using Cuts = std::array<Cut, kMostCuts>;

// Keeps what lies behind the plane (Sutherland and Hodgman, 1974).
int cut_at(const Cuts& from, int count, Vec3 normal, float limit, std::uint8_t line, Cuts& to) {
    int kept = 0;
    for (int i = 0; i < count; ++i) {
        const Cut &a = from[at(i)], &b = from[at(i + 1 == count ? 0 : i + 1)];
        const float over_a = dot(normal, a.at) - limit, over_b = dot(normal, b.at) - limit;
        if (over_a <= 0 && at(kept) < to.size()) {
            to[at(kept++)] = a;
        }
        if ((over_a <= 0) != (over_b <= 0) && at(kept) < to.size()) {
            const Vec3 where = a.at + (b.at - a.at) * (over_a / (over_a - over_b));
            to[at(kept++)] = over_a <= 0 ? Cut{where, a.out, line} : Cut{where, line, a.out};
        }
    }
    return kept;
}

// `flat` gives the plane with its face; the face of the other one that looks most against it is cut to its outline.
// `deep`: the gap of the other one's deepest corner, which need not be one of that face.
void face_points(const Side& flat, std::size_t face, float deep, const Side& other, bool flat_is_b, Quat turn_a, Vec3 offset, float reach, Fine fine, Touch& result) {
    const Vec3 out = flat.out.of(face);
    std::size_t against = 0;
    float most = std::numeric_limits<float>::infinity();
    for (std::size_t f = 0; f < at(other.how->faces()); ++f) {
        if (const float along = dot(other.out.of(f), out); along < most) {
            most = along, against = f;
        }
    }
    Cuts one, two;
    Cuts *now = &one, *next = &two;
    int count = 0;
    for (const std::uint8_t c : other.how->round(static_cast<int>(against))) {
        one[at(count)] = {other.corner.of(c), static_cast<std::uint8_t>(count == 0 ? other.how->round(static_cast<int>(against)).size() - 1 : at(count - 1)), static_cast<std::uint8_t>(count)};
        ++count;
    }
    const auto round = flat.how->round(static_cast<int>(face));
    for (std::size_t i = 0; i < round.size() && count > 0; ++i) {
        const Vec3 from = flat.corner.of(round[i]), side = cross(flat.corner.of(round[i + 1 == round.size() ? 0 : i + 1]) - from, out);
        if (const float is = length(side); is > 0) {
            count = cut_at(*now, count, side * (1 / is), dot(side, from) * (1 / is), static_cast<std::uint8_t>(64 + i), *next);
            std::swap(now, next);
        }
    }
    std::array<TouchPoint, kMostCuts + 1> found;
    int points = 0;
    const auto put = [&](Vec3 corner, std::uint32_t name) {
        if (const float gap = dot(out, corner) - flat.limit[face]; gap <= reach) {
            const Vec3 middle = turned(turn_a, corner - out * (gap / 2));  // halfway between the two surfaces
            found[at(points++)] = {middle, middle - offset, gap, name};
        }
    };
    const std::uint32_t faces = 1U << 30 | (flat_is_b ? 1U << 29 : 0U) | static_cast<std::uint32_t>(face) << 21 | static_cast<std::uint32_t>(against) << 14;
    for (int i = 0; i < count; ++i) {
        const Cut& c = (*now)[at(i)];
        put(c.at, faces | static_cast<std::uint32_t>(c.in) << 7 | c.out);
    }
    if (std::none_of(found.begin(), found.begin() + points, [&](const TouchPoint& p) { return p.gap < deep + fine.of(0.001f); })) {
        // Its deepest corner belongs to another face. It counts if it is over this one. Beside it only if the two are in each other and no point is about as
        // deep, or if there is none and they are fast: of what comes near within a step, and would be past in the next, all else would hear nothing.
        std::size_t deepest = 0;
        for (std::size_t c = 1; c < at(other.how->corners()); ++c) {
            deepest = dot(out, other.corner.of(c)) < dot(out, other.corner.of(deepest)) ? c : deepest;
        }
        const Vec3 corner = other.corner.of(deepest);
        const auto says_so = [&](const TouchPoint& p) { return p.gap < deep + fine.of(0.005f); };  // nearly: of a blade the rest may lie centimetres higher
        bool over = deep < 0 ? std::none_of(found.begin(), found.begin() + points, says_so) : points == 0 && reach > fine.of(0.05f);
        for (std::size_t i = 0; i < round.size() && !over; ++i) {
            const Vec3 from = flat.corner.of(round[i]), side = cross(flat.corner.of(round[i + 1 == round.size() ? 0 : i + 1]) - from, out);
            if (dot(side, corner - from) > 0) {
                break;
            }
            over = i + 1 == round.size();
        }
        if (over) {
            put(corner, faces | 0x3fffU);
        }
    }
    const Vec3 away = turned(turn_a, out);
    keep_four(found, points, away);
    result.away = flat_is_b ? Vec3{} - away : away;
    result.count = points;
    std::copy_n(found.begin(), points, result.point.begin());
}

struct Crossing {
    float gap = kNone;
    std::size_t a = 0, b = 0;
    Vec3 away;
};

// `middle`: of b, as a sees it.
Touch touch_sides(const Side& a, const Side& b, Vec3 middle, std::uint8_t covered, Quat turn_a, Vec3 offset, float reach, Fine fine) {
    Touch result;
    std::array<float, Hull::kRowOfFaces> gaps_a, gaps_b;
    if (!all_gaps(a, b, reach, gaps_a) || !all_gaps(b, a, reach, gaps_b)) {
        return result;
    }
    const auto allowed = [&](Vec3 away) { return covered == 0 || !through_covered({Vec3{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, covered, away); };
    const float stay = fine.of(0.001f);  // of two that are as good, the first, or it would change from step to step
    float best = kNone;
    std::size_t face = 0;
    bool of_b = false;
    const auto look = [&](const Side& s, const std::array<float, Hull::kRowOfFaces>& gaps, bool is_b) {
        for (std::size_t f = 0; f < at(s.how->faces()); ++f) {
            if (gaps[f] <= best + stay && gaps[f] <= 0) {
                continue;
            }
            const bool may = allowed(is_b ? Vec3{} - s.out.of(f) : s.out.of(f));
            if (gaps[f] > 0 && !may) {
                return false;  // beside a covered face and not yet over it: the neighbour that covers it is responsible
            }
            if (may && gaps[f] > best + stay) {
                best = gaps[f], face = f, of_b = is_b;
            }
        }
        return true;
    };
    if (!look(a, gaps_a, false) || !look(b, gaps_b, true)) {
        return result;
    }

    Edges ea, eb;
    const float least = covered == 0 ? best + a.inside + b.inside : -1;
    unpack(a, middle, least, ea), unpack(b, Vec3{} - middle, least, eb);
    Crossing crossing;
    const std::size_t many = rows(eb.count);
    for (std::size_t i = 0; i < at(ea.count); ++i) {
        const Vec3 left = ea.left.all().of(i), right = ea.right.all().of(i), along = ea.along.all().of(i);
        for (std::size_t j = 0; j < many; j += kLanes) {
            std::array<std::int32_t, kLanes> cross_each_other;
            for (std::size_t k = 0; k < kLanes; ++k) {
                const std::size_t e = j + k;
                const float l = eb.left.x[e] * along.x + eb.left.y[e] * along.y + eb.left.z[e] * along.z, r = eb.right.x[e] * along.x + eb.right.y[e] * along.y + eb.right.z[e] * along.z;
                const float m = eb.along.x[e] * left.x + eb.along.y[e] * left.y + eb.along.z[e] * left.z, n = eb.along.x[e] * right.x + eb.along.y[e] * right.y + eb.along.z[e] * right.z;
                // The arc of the one has to cross the plane of the other, the other way round as well, and both on the same half of the ball.
                cross_each_other[k] = static_cast<std::int32_t>(l * r < 0) & static_cast<std::int32_t>(m * n < 0) & static_cast<std::int32_t>(l * n < 0);
            }
            std::int32_t any = 0;
            for (const std::int32_t one : cross_each_other) {
                any |= one;
            }
            for (std::size_t k = 0; any != 0 && k < kLanes; ++k) {
                if (cross_each_other[k] == 0) {
                    continue;
                }
                const Vec3 both = cross(along, eb.along.all().of(j + k));
                const float squared = dot(both, both);
                if (squared < 1e-4f) {
                    continue;  // side by side: the faces say it all
                }
                const Vec3 away = both * ((dot(both, left + right) < 0 ? -1.0f : 1.0f) / std::sqrt(squared));
                const float gap = dot(away, b.corner.of(b.how->edge(eb.name[j + k]).from) - a.corner.of(a.how->edge(ea.name[i]).from));
                if (gap > reach) {
                    return result;
                }
                if (gap <= crossing.gap && gap <= 0) {
                    continue;
                }
                if (const bool may = allowed(away); may && gap > crossing.gap) {
                    crossing = {gap, ea.name[i], eb.name[j + k], away};
                } else if (!may && gap > 0) {
                    return result;
                }
            }
        }
    }
    if (best == kNone && crossing.gap == kNone) {
        return result;
    }
    const float face_is_better = fine.of(0.004f);  // it gives up to four points and rests quietly, an edge gives one
    if (crossing.gap > best + face_is_better) {
        const Hull::Edge one = a.how->edge(static_cast<int>(crossing.a)), two = b.how->edge(static_cast<int>(crossing.b));
        const Vec3 a0 = a.corner.of(one.from), a1 = a.corner.of(one.to), b0 = b.corner.of(two.from), b1 = b.corner.of(two.to);
        const Vec3 half_a = (a1 - a0) * 0.5f, half_b = (b1 - b0) * 0.5f, middle_a = (a0 + a1) * 0.5f, middle_b = (b0 + b1) * 0.5f;
        const Nearest n = nearest_of_lines(half_a, half_b, middle_b - middle_a);
        const Vec3 where = turned(turn_a, (middle_a + half_a * n.on_first + middle_b + half_b * n.on_second) * 0.5f);
        result.away = turned(turn_a, crossing.away);
        result.count = 1;
        result.point[0] = {where, where - offset, crossing.gap, 1U << 31 | static_cast<std::uint32_t>(crossing.a) << 8 | static_cast<std::uint32_t>(crossing.b)};
        return result;
    }
    if (of_b) {
        face_points(b, face, best, a, true, turn_a, offset, reach, fine, result);
    } else {
        face_points(a, face, best, b, false, turn_a, offset, reach, fine, result);
    }
    return result;
}

}  // namespace

void ready_for_hulls() { (void)cube(); }

Touch touch_hull(const Solid& a, Quat turn_a, const Solid& hull, Quat turn, Vec3 offset, float reach, Fine fine) {
    if (a.shape == Shape::ball || a.shape == Shape::capsule) {  // these are asked as the hull sees them
        Touch t = a.shape == Shape::ball ? touch_hull_ball(*hull.hull, turn, a.half.x, Vec3{} - offset, reach, fine)
                                         : touch_hull_capsule(*hull.hull, turn, turned(turn_a, {0, a.half.y, 0}), a.half.x, Vec3{} - offset, reach, fine);
        t.away = Vec3{} - t.away;
        for (TouchPoint& p : t.point) {
            std::swap(p.on_a, p.on_b);
        }
        return t;
    }
    const Quat in = back(turn_a);
    TurnedSide room_a, room_b;
    const Vec3 middle = turned(in, offset);
    const Side b = turned_side(*hull.hull, matrix(in * turn), middle, room_b);
    return a.shape == Shape::box ? touch_sides(stretched(a.half, room_a), b, middle, a.covered, turn_a, offset, reach, fine) : touch_sides(as_it_is(*a.hull), b, middle, 0, turn_a, offset, reach, fine);
}

}  // namespace engine::rigid

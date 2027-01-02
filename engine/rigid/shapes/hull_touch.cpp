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

#include "engine/rigid/shapes/capsule.hpp"
#include "engine/rigid/shapes/hull.hpp"
#include "engine/rigid/shapes/hull_known.hpp"
#include "engine/rigid/shapes/hull_side.hpp"
#include "engine/rigid/shapes/keep_four.hpp"
#include "engine/rigid/shapes/outline.hpp"

namespace engine::rigid {

using namespace hulls;

namespace {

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

// Of more than four points those of the step before stay, for as long as no other is clearly deeper: if every wobble chose others, a slab with nine corners
// would tip from one to the next for ever, and creep by a millimetre a second. Returns whether it is so, and then they are in front.
bool keep_those(std::span<TouchPoint> found, const std::array<std::uint32_t, 4>& names, float clearly) {
    if (found.size() <= names.size()) {
        return false;
    }
    const auto gap = [](const TouchPoint& p) { return p.gap; };
    const float deepest = gap(*std::ranges::min_element(found, {}, gap));
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto one = std::ranges::find(found.subspan(i), names[i], &TouchPoint::name);
        if (one == found.end()) {
            return false;
        }
        std::swap(found[i], *one);
    }
    return std::ranges::min(found.first(names.size()), {}, gap).gap <= deepest + clearly;
}

// `flat` gives the plane with its face; the face of the other one that looks most against it is cut to its outline.
// `deep`: the gap of the other one's deepest corner, which need not be one of that face.
void face_points(const Side& flat, std::size_t face, float deep, const Side& other, bool flat_is_b, Quat turn_a, Vec3 offset, float reach, Fine fine, std::array<std::uint32_t, 4>& names, Touch& result) {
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
    if (keep_those(std::span(found).first(at(points)), names, fine.of(0.001f))) {
        points = 4;
    } else {
        keep_four(found, points, away);
    }
    for (std::size_t i = 0; i < names.size(); ++i) {
        names[i] = i < at(points) ? found[i].name : 0;
    }
    result.away = flat_is_b ? Vec3{} - away : away;
    result.count = points;
    std::copy_n(found.begin(), points, result.point.begin());
}

struct Crossing {
    float gap = kNone;
    std::size_t a = 0, b = 0;
    Vec3 away;
};

// One pair of edges: the direction across both, and the gap along it. False: they lie side by side, and the faces say it all.
bool cross_edges(const Side& a, std::size_t i, const Side& b, std::size_t k, Vec3 along_a, Vec3 along_b, Vec3 outwards, Crossing& out) {
    const Vec3 both = cross(along_a, along_b);
    const float squared = dot(both, both);
    if (squared < kSideBySide) {
        return false;
    }
    const Vec3 away = both * ((dot(both, outwards) < 0 ? -1.0f : 1.0f) / std::sqrt(squared));
    out = {dot(away, b.corner.of(b.how->edge(static_cast<int>(k)).from) - a.corner.of(a.how->edge(static_cast<int>(i)).from)), i, k, away};
    return true;
}

// Returns how far the two edges are apart.
float edge_point(const Side& a, const Side& b, const Crossing& crossing, Quat turn_a, Vec3 offset, Touch& result) {
    const Hull::Edge one = a.how->edge(static_cast<int>(crossing.a)), two = b.how->edge(static_cast<int>(crossing.b));
    const Vec3 a0 = a.corner.of(one.from), a1 = a.corner.of(one.to), b0 = b.corner.of(two.from), b1 = b.corner.of(two.to);
    const Vec3 half_a = (a1 - a0) * 0.5f, half_b = (b1 - b0) * 0.5f, middle_a = (a0 + a1) * 0.5f, middle_b = (b0 + b1) * 0.5f;
    const Nearest n = nearest_of_lines(half_a, half_b, middle_b - middle_a);
    const Vec3 where = turned(turn_a, (middle_a + half_a * n.on_first + middle_b + half_b * n.on_second) * 0.5f);
    result.away = turned(turn_a, crossing.away);
    result.count = 1;
    result.point[0] = {where, where - offset, crossing.gap, 1U << 31 | static_cast<std::uint32_t>(crossing.a) << 8 | static_cast<std::uint32_t>(crossing.b)};
    return length(n.between);
}

struct Pair {  // `middle`: of b, as a sees it
    Vec3 middle;
    std::uint8_t covered;
    Quat turn_a;
    Vec3 offset;
    float reach;
    Fine fine;
    float stay() const { return fine.of(0.001f); }            // of two that are as good, the first
    float face_is_better() const { return fine.of(0.004f); }  // it gives up to four points and rests quietly, an edge gives one
    bool allowed(Vec3 away) const { return covered == 0 || !through_covered({Vec3{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, covered, away); }
};

// What led out a while ago is good enough if nothing else can be better by more than is allowed to what led out before. `most`: how large the gaps can be by now.
bool still_leads(const Side& a, const Side& b, const Pair& pair, LastSearch& known, AtMost most, float unsure, Touch& result) {
    if (known.edges) {
        const Hull::Edge one = a.how->edge(known.one), two = b.how->edge(known.two);
        Crossing c;
        if (!cross_edges(a, known.one, b, known.two, unit(a.corner.of(one.to) - a.corner.of(one.from)), unit(b.corner.of(two.to) - b.corner.of(two.from)), a.out.of(one.left) + a.out.of(one.right), c)) {
            return false;
        }
        if (c.gap > pair.reach || c.gap < most.all - pair.stay() / 2 || c.gap < most.faces + pair.face_is_better()) {
            return false;  // it gets no favour over a face: heaps in which it did took twice as long to come to rest
        }
        const float ends = -lowest(a.corner, a.how->corners(), Vec3{} - c.away), begins = lowest(b.corner, b.how->corners(), c.away);
        if (c.gap - (begins - ends) > unsure) {
            return false;  // other corners stick out farther by now
        }
        edge_point(a, b, c, pair.turn_a, pair.offset, result);
        return true;
    }
    const Side &flat = known.of_b ? b : a, &other = known.of_b ? a : b;
    const float gap = gap_over(flat, known.one, other);
    if (gap > pair.reach || gap < most.faces - pair.stay() || gap < most.all - pair.face_is_better()) {
        return false;
    }
    face_points(flat, known.one, gap, other, known.of_b, pair.turn_a, pair.offset, pair.reach, pair.fine, known.points, result);
    return result.count > 0;  // else it still leads out farthest, but nothing is over it any more
}

// The largest gap of all pairs of edges that matter. False: there is one that parts the two, or may not be used.
bool search_edges(const Side& a, const Side& b, const Pair& pair, float best, Crossing& crossing) {
    Edges ea, eb;
    const float least = pair.covered == 0 ? best + a.inside + b.inside : -1;
    unpack(a, pair.middle, least, ea), unpack(b, Vec3{} - pair.middle, least, eb);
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
                Crossing c;
                if (cross_each_other[k] == 0 || !cross_edges(a, ea.name[i], b, eb.name[j + k], along, eb.along.all().of(j + k), left + right, c)) {
                    continue;
                }
                if (c.gap > pair.reach) {
                    crossing = c;
                    return false;
                }
                if (c.gap <= crossing.gap && c.gap <= 0) {
                    continue;
                }
                if (const bool may = pair.allowed(c.away); may && c.gap > crossing.gap) {
                    crossing = c;
                } else if (!may && c.gap > 0) {
                    crossing = {};
                    return false;
                }
            }
        }
    }
    return true;
}

// `known`: what was found last, and gets what is found now. Without it each pair is looked at as if for the first time.
Touch touch_sides(const Side& a, const Side& b, const Pair& pair, Quat turn, AtMost most, float unsure, LastSearch& known) {
    Touch result;
    const LastSearch before = known;
    const bool led = before.says == LastSearch::Says::leads;
    if (led && pair.covered == 0 && still_leads(a, b, pair, known, most, unsure, result)) {
        return result;
    }
    known = {.turn = turn, .offset = pair.middle, .points = before.points};
    const auto parts = [&](bool edges, bool of_b, std::size_t one, std::size_t two) { known.says = LastSearch::Says::parts, known.edges = edges, known.of_b = of_b, known.one = static_cast<std::uint8_t>(one), known.two = static_cast<std::uint8_t>(two); };
    std::array<float, Hull::kRowOfFaces> gaps_a, gaps_b;
    if (const int f = all_gaps(a, b, pair.reach, gaps_a); f >= 0) {
        parts(false, false, at(f), 0);
        return result;
    }
    if (const int f = all_gaps(b, a, pair.reach, gaps_b); f >= 0) {
        parts(false, true, at(f), 0);
        return result;
    }
    float best = kNone;
    std::size_t face = 0;
    bool of_b = false;
    const auto look = [&](const Side& s, const std::array<float, Hull::kRowOfFaces>& gaps, bool is_b) {
        for (std::size_t f = 0; f < at(s.how->faces()); ++f) {
            if (gaps[f] <= best + pair.stay() && gaps[f] <= 0) {
                continue;
            }
            const bool may = pair.allowed(is_b ? Vec3{} - s.out.of(f) : s.out.of(f));
            if (gaps[f] > 0 && !may) {
                return false;  // beside a covered face and not yet over it: the neighbour that covers it is responsible
            }
            if (may && gaps[f] > best + pair.stay()) {
                best = gaps[f], face = f, of_b = is_b;
            }
        }
        return true;
    };
    if (!look(a, gaps_a, false) || !look(b, gaps_b, true)) {
        return result;
    }
    known.faces = std::max(*std::max_element(gaps_a.begin(), gaps_a.begin() + a.how->faces()), *std::max_element(gaps_b.begin(), gaps_b.begin() + b.how->faces()));
    // What led before goes on for as long as it is nearly as good, or a pair that hovers between two would have other points in every step.
    if (led && !before.edges && pair.covered == 0) {
        if (const float was = (before.of_b ? gaps_b : gaps_a)[before.one]; was >= known.faces - pair.stay()) {
            best = was, face = before.one, of_b = before.of_b;
        }
    }
    Crossing crossing;
    known.most = most.all;
    if (!led || pair.covered != 0 || known.most > best + pair.face_is_better() - unsure) {  // else no edge can win
        if (!search_edges(a, b, pair, best, crossing)) {
            if (crossing.gap > pair.reach) {
                parts(true, false, crossing.a, crossing.b);
            }
            return result;
        }
        known.most = std::max(known.faces, crossing.gap);
    }
    if (best == kNone && crossing.gap == kNone) {
        return result;
    }
    float apart = std::numeric_limits<float>::infinity();
    if (crossing.gap > best + pair.face_is_better()) {
        known.edges = true, known.one = static_cast<std::uint8_t>(crossing.a), known.two = static_cast<std::uint8_t>(crossing.b);
        apart = edge_point(a, b, crossing, pair.turn_a, pair.offset, result);
    } else {
        known.of_b = of_b, known.one = static_cast<std::uint8_t>(face);
        face_points(of_b ? b : a, face, best, of_b ? a : b, of_b, pair.turn_a, pair.offset, pair.reach, pair.fine, known.points, result);
        for (const TouchPoint& p : std::span(result.point).first(at(result.count))) {
            apart = (p.name & 0x3fffU) == 0x3fffU ? apart : std::min(apart, p.gap);  // it is over the face, so the two are no farther apart
        }
    }
    if (result.count == 0) {
        known = {};
        return led ? touch_sides(a, b, pair, turn, most, unsure, known) : result;  // what led before has nothing over it: then it has no say
    }
    known.says = LastSearch::Says::leads;
    if (known.most > 0) {  // of two that are apart the nearest places may be corners, and along the line between those there is more room than along any that was asked about
        known.most = std::max(known.most, apart);
    }
    return result;
}

}  // namespace

void ready_for_hulls() { (void)cube(); }

Touch touch_hull(const Solid& a, Quat turn_a, const Solid& hull, Quat turn, Vec3 offset, float reach, Fine fine, LastSearch* known) {
    if (a.shape == Shape::ball || a.shape == Shape::capsule) {  // these are asked as the hull sees them
        Touch t = a.shape == Shape::ball ? touch_hull_ball(*hull.hull, turn, a.half.x, Vec3{} - offset, reach, fine)
                                         : touch_hull_capsule(*hull.hull, turn, turned(turn_a, {0, a.half.y, 0}), a.half.x, Vec3{} - offset, reach, fine);
        t.away = Vec3{} - t.away;
        for (TouchPoint& p : t.point) {
            std::swap(p.on_a, p.on_b);
        }
        return t;
    }
    const Quat in = back(turn_a), seen = in * turn;
    const Vec3 middle = turned(in, offset);
    const Mat3 m = matrix(seen);
    LastSearch none;
    LastSearch& what = known != nullptr ? *known : none;
    if (what.says == LastSearch::Says::parts && still_parts(what, a, *hull.hull, m, middle, reach)) {
        return {};
    }
    const bool box = a.shape == Shape::box;
    const float far_a = box ? length(a.half) : a.hull->reach(), far_b = hull.hull->reach();
    TurnedSide room_a, room_b;
    const Side side_a = box ? stretched(a.half, room_a) : as_it_is(*a.hull), side_b = turned_side(*hull.hull, m, middle, room_b);
    return touch_sides(side_a, side_b, {middle, box ? a.covered : std::uint8_t{0}, turn_a, offset, reach, fine}, seen, at_most_now(what, seen, middle, far_a, far_b), unsure_of(middle, far_a, far_b), what);
}

}  // namespace engine::rigid

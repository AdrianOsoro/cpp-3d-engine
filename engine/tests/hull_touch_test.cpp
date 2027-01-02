// Where hulls touch. A hull of eight corners must say what the box says; whatever two hulls say is held against a slow search over every direction there is, in
// double; the nearest places to balls and capsules against the two sentences that make a place the nearest; and lines and balls that fly against small steps.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <limits>
#include <print>
#include <string>
#include <vector>

#include "engine/rigid/shapes/hull.hpp"
#include "engine/rigid/shapes/hull_near.hpp"
#include "engine/rigid/shapes/hull_touch.hpp"
#include "engine/rigid/shapes/on_way.hpp"
#include "engine/rigid/shapes/ray.hpp"
#include "engine/rigid/shapes/touch.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kFaceIsBetter = 0.004f, kStay = 0.001f;  // metres, as touch() has them
double wide(float v) { return static_cast<double>(v); }

struct Chance {
    Dice dice;
    float some(float low, float high) { return low + (high - low) * (static_cast<float>(dice.next(1'000'001)) / 1'000'000); }
    Vec3 in_box() { return {some(-1, 1), some(-1, 1), some(-1, 1)}; }
    Vec3 on_ball() {
        for (;;) {
            if (const Vec3 v = in_box(); dot(v, v) < 1 && dot(v, v) > 0.01f) {
                return unit(v);
            }
        }
    }
    Quat turn() { return evened(Quat{some(-1, 1), some(-1, 1), some(-1, 1), some(-1, 1) + 0.01f}); }
    // Every fourth turn is one by right angles: then faces and edges lie along each other.
    Quat any_turn() {
        const auto right = [&] { return 1.5707963f * static_cast<float>(dice.next(4)); };
        return dice.next(4) != 0 ? turn() : turn_about({0, 1, 0}, right()) * turn_about({1, 0, 0}, right());
    }
};

std::vector<Vec3> corners_of(Vec3 half) {
    std::vector<Vec3> p;
    for (int i = 0; i < 8; ++i) {
        p.push_back({i % 2 == 0 ? -half.x : half.x, i / 2 % 2 == 0 ? -half.y : half.y, i / 4 == 0 ? -half.z : half.z});
    }
    return p;
}
Hull stone(Chance& chance, int most) {
    const Vec3 size{chance.some(0.3f, 1), chance.some(0.3f, 1), chance.some(0.3f, 1)};
    std::vector<Vec3> p;
    for (int i = 0; i < 4 * most; ++i) {
        const Vec3 v = chance.on_ball();
        p.push_back({v.x * size.x, v.y * size.y, v.z * size.z});
    }
    return Hull(p, most);
}

// Thin and sharp: a wedge like the blade of an axe, a needle with a point, and a crate whose upper edges are off by a tenth of a millimetre.
Hull sharp(Chance& chance, int kind) {
    std::vector<Vec3> p;
    if (kind == 0) {
        const float wide = chance.some(0.05f, 0.15f);
        p = {{-0.5f, -wide, -0.4f}, {-0.5f, wide, -0.4f}, {-0.5f, -wide, 0.4f}, {-0.5f, wide, 0.4f}, {0.5f, 0, -0.4f}, {0.5f, 0, 0.4f}};
    } else if (kind == 1) {
        for (int i = 0; i < 6; ++i) {
            p.push_back(turned(turn_about({1, 0, 0}, 1.0471976f * static_cast<float>(i)), {-0.4f, chance.some(0.04f, 0.1f), 0}));
        }
        p.push_back({0.8f, 0, 0});
    } else {
        constexpr float kOff = 1e-4f;
        for (const float x : {-0.5f, 0.5f}) {
            for (const float z : {-0.5f, 0.5f}) {
                p.push_back({x, -0.5f, z}), p.push_back({x, 0.5f - kOff, z}), p.push_back({x > 0 ? x - kOff : x + kOff, 0.5f, z > 0 ? z - kOff : z + kOff});
            }
        }
    }
    return Hull(p);
}
Hull any_hull(Chance& chance, int i) { return i % 2 == 0 ? stone(chance, 8 + static_cast<int>(chance.dice.next(25))) : sharp(chance, static_cast<int>(chance.dice.next(3))); }

float least_gap(const Touch& t) {
    float least = std::numeric_limits<float>::infinity();
    for (int i = 0; i < t.count; ++i) {
        least = std::min(least, t.point[static_cast<std::size_t>(i)].gap);
    }
    return least;
}

// The gap between two hulls along a direction that leads from a to b, in double.
struct Wide {
    double x, y, z;
};
Wide widened(Vec3 v) { return {wide(v.x), wide(v.y), wide(v.z)}; }
double dot_of(Wide a, Wide b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
struct Cloud {
    std::vector<Wide> corner, out, along;
};
Cloud cloud_of(const Hull& h, Quat turn, Vec3 at) {
    Cloud c;
    for (int i = 0; i < h.corners(); ++i) {
        c.corner.push_back(widened(turned(turn, h.corner(i)) + at));
    }
    for (int i = 0; i < h.faces(); ++i) {
        c.out.push_back(widened(turned(turn, h.out(i))));
    }
    for (int i = 0; i < h.edges(); ++i) {
        c.along.push_back(widened(turned(turn, unit(h.corner(h.edge(i).to) - h.corner(h.edge(i).from)))));
    }
    return c;
}
double gap_along(const Cloud& a, const Cloud& b, Wide way) {
    double high = -1e30, low = 1e30;
    for (const Wide& c : a.corner) {
        high = std::max(high, dot_of(c, way));
    }
    for (const Wide& c : b.corner) {
        low = std::min(low, dot_of(c, way));
    }
    return low - high;
}
// The largest gap of any direction: all faces and every edge across every other.
double slow_gap(const Cloud& a, const Cloud& b) {
    double most = -1e30;
    for (const Wide& n : a.out) {
        most = std::max(most, gap_along(a, b, n));
    }
    for (const Wide& n : b.out) {
        most = std::max(most, gap_along(a, b, {-n.x, -n.y, -n.z}));
    }
    for (const Wide& p : a.along) {
        for (const Wide& q : b.along) {
            const Wide n{p.y * q.z - p.z * q.y, p.z * q.x - p.x * q.z, p.x * q.y - p.y * q.x};
            if (const double is = std::sqrt(dot_of(n, n)); is > 0.01) {
                most = std::max({most, gap_along(a, b, {n.x / is, n.y / is, n.z / is}), gap_along(a, b, {-n.x / is, -n.y / is, -n.z / is})});
            }
        }
    }
    return most;
}

// A box and a hull of its eight corners, against all four kinds.
void test_as_box() {
    Chance chance;
    int met = 0, asked = 0, other_count = 0, beside = 0;
    std::array<double, 5> off{};
    for (int i = 0; i < (kWatched ? 4'000 : 40'000); ++i) {
        const Vec3 half{chance.some(0.1f, 1), chance.some(0.1f, 1), chance.some(0.1f, 1)}, half_b{chance.some(0.1f, 1), chance.some(0.1f, 1), chance.some(0.1f, 1)};
        const Hull hull(corners_of(half)), hull_b(corners_of(half_b));
        const Solid box{.half = half}, as_hull = solid_of(hull);
        const Quat own = chance.any_turn(), turn = chance.any_turn(), of_hull = own * back(hull.lies().turn);  // it lies along the axes of its weight, in whatever order those are
        const Vec3 offset = chance.in_box() * 1.6f;
        const float reach = i % 2 == 0 ? 0.02f : 0.4f;
        const int kind = i % 5;
        const Solid other = kind == 0   ? Solid{.half = half_b}
                            : kind == 1 ? Solid{.shape = Shape::ball, .half = {half_b.x, 0, 0}}
                            : kind == 2 ? Solid{.shape = Shape::capsule, .half = {half_b.x / 3, half_b.y, 0}}
                            : kind == 3 ? solid_of(hull_b)
                                        : Solid{.shape = Shape::ball, .half = {1e-3f, 0, 0}};
        const Touch is = touch(as_hull, of_hull, other, kind == 3 ? turn * back(hull_b.lies().turn) : turn, offset, reach);
        const Touch should = touch(box, own, kind == 3 ? Solid{.half = half_b} : other, turn, offset, reach);
        ++asked;
        const float a = least_gap(is), b = least_gap(should);
        if (is.count == 1 && should.count == 0 && reach > 0.05f && (is.point[0].name & 0x3fffU) == 0x3fffU) {
            ++beside;  // no part of one face is over the other: for what may be fast a hull then gives its nearest corner all the same
            continue;
        }
        if ((is.count > 0) != (should.count > 0)) {
            CHECK(std::abs(std::min(a, b) - reach) < 2e-3f || std::min(a, b) > reach - 2e-3f);  // just at the end of the reach
            continue;
        }
        if (is.count == 0) {
            continue;
        }
        ++met;
        const bool round = kind == 1 || kind == 4;
        // Of two ways out that are nearly as short either may win. Apart there is only one shortest way, but of a face and an edge both are taken for planes there.
        const float may = round ? 2e-6f : kFaceIsBetter + 2 * kStay;
        off[static_cast<std::size_t>(kind)] = std::max(off[static_cast<std::size_t>(kind)], wide(std::abs(a - b)));
        if (!(std::abs(a - b) < may) && (round || std::min(a, b) < 0)) {
            std::println(stderr, "kind {}: the hull says {}, the box {}; {} and {} points; away {} {} {} and {} {} {}", kind, a, b, is.count, should.count, is.away.x, is.away.y, is.away.z, should.away.x, should.away.y, should.away.z);
        }
        CHECK(std::abs(a - b) < may || (!round && std::min(a, b) > 0));
        if (dot(is.away, should.away) > 0.99999f) {
            other_count += is.count != should.count ? 1 : 0;
            CHECK(std::abs(a - b) < 3e-3f);
        }
    }
    std::println("a hull of eight corners and the box: {} pairs, {} touch; gaps differ by at most {:.2g} m (box), {:.2g} (ball), {:.2g} (capsule), {:.2g} (hull), {:.2g} (point); {} times another number of points, {} times one from beside the face", asked, met, off[0], off[1], off[2], off[3], off[4], other_count, beside);
    CHECK(met > asked / 4 && other_count < met / 50 && beside < met / 50);
}

void test_two_hulls() {
    Chance chance;
    double deep = 0, late = 0, over = 0;
    int in = 0, out = 0, edges = 0, pairs = 0, beside = 0;
    for (int i = 0; i < (kWatched ? 90 : 1600); ++i) {
        const Hull a = any_hull(chance, i), b = any_hull(chance, i / 2);
        const Quat ta = chance.any_turn(), tb = chance.any_turn();
        const Cloud ca = cloud_of(a, ta, {});
        const Vec3 way = chance.on_ball();
        for (float far = 0.3f; far < 2.2f; far += 0.31f) {
            const Vec3 offset = way * far;
            const Cloud cb = cloud_of(b, tb, offset);
            const double most = slow_gap(ca, cb);
            const float reach = 0.05f;
            const Touch t = touch(solid_of(a), ta, solid_of(b), tb, offset, reach);
            ++pairs;
            CHECK(t.count <= 4 && !t.full);
            if (most > wide(reach) + 1e-5) {
                ++out;
                CHECK(t.count == 0);
                continue;
            }
            if (t.count == 0) {
                CHECK(most > -1e-5);  // two faces that look at each other, but lie side by side
                continue;
            }
            ++in;
            edges += (t.point[0].name >> 31) != 0 ? 1 : 0;
            CHECK(std::abs(length(t.away) - 1) < 1e-5f);
            const double says = gap_along(ca, cb, widened(t.away));
            deep = std::max(deep, most - says);
            CHECK(most - says < wide(kFaceIsBetter + 2 * kStay) + 1e-5 && says <= most + 1e-5);
            const float least = least_gap(t);
            if (most < 0 && wide(least) - says > 0.002) {  // its deepest corner is not over the face that leads out
                ++beside;
            }
            late = std::max(late, most < 0 ? wide(least) - says : 0);
            CHECK(most > 0 || wide(least) - says < 0.0051);
            if ((t.point[0].name >> 31) != 0) {  // it has measured between two edges, and no corner may stand out farther than those
                over = std::max(over, wide(t.point[0].gap) - says);
                CHECK(wide(t.point[0].gap) - says < 1e-5);
            }
            for (int k = 0; k < t.count; ++k) {
                const TouchPoint& p = t.point[static_cast<std::size_t>(k)];
                CHECK(p.gap <= reach && wide(p.gap) > says - 1e-5 && length(p.on_a - p.on_b - offset) < 1e-6f);
                for (int m = 0; m < k; ++m) {
                    CHECK(p.name != t.point[static_cast<std::size_t>(m)].name);
                }
            }
            // The other way round it is the same but for which of two nearly equal ways wins.
            const Touch back_to = touch(solid_of(b), tb, solid_of(a), ta, Vec3{} - offset, reach);
            CHECK(back_to.count > 0 && std::abs(gap_along(ca, cb, widened(Vec3{} - back_to.away)) - says) < wide(kFaceIsBetter + 2 * kStay) + 1e-5);
        }
    }
    std::println("two hulls of 8 to 32 corners: {} pairs, {} in reach, {} by edges, {} apart; the way out is longer than the shortest by at most {:.2g} m, {} times the deepest corner is beside the face, and no overlap is told smaller than it is by more than {:.2g} m, by edges {:.2g}", pairs, in, edges, out, deep, beside, late, over);
    CHECK(in > pairs / 10 && out > pairs / 10 && edges > 10);
}

// A place on a hull is the nearest to a point if and only if it is in the hull, and the hull ends there in the direction to the point.
void test_near() {
    Chance chance;
    double wrong = 0, aside = 0;
    for (int i = 0; i < (kWatched ? 500 : 5'000); ++i) {
        const Hull h = stone(chance, 8 + static_cast<int>(chance.dice.next(57)));
        for (int k = 0; k < 20; ++k) {
            const Vec3 p = chance.in_box() * 1.5f;
            const NearHull near = nearest_on(h, p);
            float high = -1e9f, ends = -1e9f;
            for (int f = 0; f < h.faces(); ++f) {
                high = std::max(high, dot(h.out(f), near.at) - h.limit(f));
            }
            for (int c = 0; c < h.corners(); ++c) {
                ends = std::max(ends, dot(near.out, h.corner(c)));
            }
            const double side = std::max(wide(std::abs(ends - dot(near.out, near.at))) - 4e-7 / std::max(wide(near.far), 1e-5), 0.0);  // from very near its direction is mostly rounding. And of places whose distance is the same in a float, up to half a mm apart, any may win
            const double off = std::max({wide(std::abs(high)), wide(length(near.at + near.out * near.far - p))});
            wrong = std::max(wrong, off);
            CHECK(off < 2e-5 && side < 5e-4);
            aside = std::max(aside, side);
        }
    }
    std::println("nearest places: off the surface and the way to the point by at most {:.2g} m; the hull sticks out beyond them by at most {:.2g} m", wrong, aside);
}

void test_capsules() {
    Chance chance;
    double wrong = 0, longer = 0;
    int in = 0, beside = 0, two = 0;
    for (int i = 0; i < (kWatched ? 200 : 5'000); ++i) {
        const Hull h = stone(chance, 8 + static_cast<int>(chance.dice.next(25)));
        const float half = chance.some(0.05f, 1), skin = chance.some(0.02f, 0.3f);
        const Solid pill{.shape = Shape::capsule, .half = {skin, half, 0}};
        const Quat turn = chance.any_turn(), own = chance.any_turn();
        const Vec3 offset = chance.in_box() * 1.7f, line = turned(turn, {0, half, 0});
        const Touch t = touch(pill, turn, solid_of(h), own, Vec3{} - offset, 10);
        CHECK(t.count > 0);
        // Along the line in small steps: how near does it come?
        double least = 1e9;
        for (int k = 0; k <= 400; ++k) {
            least = std::min(least, wide(nearest_on(h, turned(back(own), offset + line * (static_cast<float>(k) / 200 - 1))).far));
        }
        const float says = least_gap(t) + skin;
        two += t.count > 1 ? 1 : 0;
        if (least > 1e-4) {
            ++beside;
            wrong = std::max(wrong, std::abs(wide(says) - least));
            CHECK(std::abs(wide(says) - least) < 2e-3 * wide(half) + 5.1e-4);
        } else if (least < -1e-4) {  // in each other: no direction is shorter
            ++in;
            const auto deep = [&](Vec3 away) {  // from the pill to the hull
                float high = -1e9f;
                for (int c = 0; c < h.corners(); ++c) {
                    high = std::max(high, -dot(away, turned(own, h.corner(c))));
                }
                return -dot(away, offset) - std::abs(dot(away, line)) - high;
            };
            const float is = deep(t.away);
            float best = is;
            for (int k = 0; k < 300; ++k) {
                best = std::max(best, deep(chance.on_ball()));
            }
            for (int e = 0; e < h.edges(); ++e) {
                const Vec3 across = cross(turned(own, h.corner(h.edge(e).to) - h.corner(h.edge(e).from)), line);
                if (length(across) > 0.02f * half * length(h.corner(h.edge(e).to) - h.corner(h.edge(e).from))) {
                    best = std::max({best, deep(unit(across)), deep(unit(across) * -1)});
                }
            }
            longer = std::max(longer, wide(best - is));
            CHECK(best - is < kFaceIsBetter + 1e-5f && std::abs(says - is) < 6e-4f);
        }
    }
    // A line that only just touches an edge, from every side: no direction can be told from no distance, and yet the way out is short.
    const Hull cube(corners_of({0.5f, 0.5f, 0.5f}));
    for (int i = 0; i < 2000; ++i) {
        const float off = std::array{0.0f, 3e-8f, 3e-7f, 1e-6f, 5e-6f}[static_cast<std::size_t>(i % 5)], steep = chance.some(0.01f, 1.56f), on = chance.some(-1, 1);
        const Vec3 along{-std::cos(steep), std::sin(steep), chance.some(-1, 1)}, line = unit(along) * 0.4f, at = Vec3{0.5f + off, 0.5f + off, chance.some(-0.4f, 0.4f)} - line * on;
        const Quat lies = back(cube.lies().turn);
        const Touch t = touch_hull_capsule(cube, lies, line, 0.1f, at, 0.02f, {});
        CHECK(t.count > 0 && t.away.x > -1e-3f && t.away.y > -1e-3f);
        const float ends = std::max(dot(t.away, at + line), dot(t.away, at - line)) - 2 * std::abs(dot(t.away, line)), high = (t.away.x + t.away.y + std::abs(t.away.z)) * 0.5f;
        CHECK(ends - high > -kFaceIsBetter - 1e-5f);
        CHECK(std::abs(least_gap(t) + 0.1f) < kFaceIsBetter + 1e-4f);
    }
    std::println("capsules: {} beside the hull, off by at most {:.2g} m; {} with their line in it, the way out longer than the shortest by at most {:.2g} m; {} with two points", beside, wrong, in, longer, two);
    CHECK(in > 100 / (kWatched ? 20 : 1) && beside > 100 / (kWatched ? 2 : 1) && two > 10);
}

// What flies: against the box, and for stones by asking where it is when it says that it is there.
void test_flying() {
    Chance chance;
    double off = 0, on = 0;
    int met = 0, stones = 0;
    for (int i = 0; i < (kWatched ? 2'000 : 10'000); ++i) {
        const Vec3 half{chance.some(0.1f, 1), chance.some(0.1f, 1), chance.some(0.1f, 1)};
        const Hull hull(corners_of(half));
        const Quat turn = chance.any_turn(), of_hull = turn * back(hull.lies().turn);
        const Vec3 from = chance.in_box() * 2.5f, way = (chance.in_box() - from) * chance.some(0.2f, 2);
        const float radius = i % 3 == 0 ? 0 : chance.some(0.01f, 0.5f), thicker = chance.some(0, 0.3f);
        Vec3 out_a, out_b;
        const Solid box{.half = half};
        const float a = radius > 0 ? ball_enters(box, turn, from, way, radius, &out_a) : enters(box, turn, from, way, &out_a);
        const float b = radius > 0 ? ball_enters(solid_of(hull), of_hull, from, way, radius, &out_b) : enters(solid_of(hull), of_hull, from, way, &out_b);
        met += a < 1 ? 1 : 0;
        if ((a < 1) != (b < 1)) {  // it only brushes it
            CHECK(std::abs(a - b) * length(way) < 0.02f || std::abs(length(from + way * std::min(a, b) - nearest_in(box, turn, from + way * std::min(a, b))) - radius) < 1e-5f);
            continue;
        }
        off = std::max(off, wide(std::abs(a - b) * length(way)));
        CHECK(std::abs(a - b) * length(way) < 1e-3f && (a == 1 || dot(out_a, out_b) > 0.999f || radius == 0));
        CHECK(std::abs(ball_enters(box, turn, from, way, thicker) - enters_thick(solid_of(hull), thicker, of_hull, from, way)) * length(way) < 1e-4f);
        const Vec3 in_box = nearest_in(box, turn, from), in_hull = nearest_in(solid_of(hull), of_hull, from);
        CHECK(length(in_box - in_hull) < 2e-3f && std::abs(length(from - in_box) - length(from - in_hull)) < 2e-6f);

        const Hull round = stone(chance, 24);
        const float part = ball_enters(solid_of(round), turn, from, way, radius);
        const auto far = [&](float share) { return nearest_on(round, turned(back(turn), from + way * share)).far; };
        if (far(0) <= radius) {
            CHECK(part == 1);
            continue;
        }
        if (part < 1) {
            ++stones;
            on = std::max(on, wide(std::abs(far(part) - radius)));
            CHECK(std::abs(far(part) - radius) < 1e-4f);
        }
        for (int k = 0; k < 100; ++k) {
            CHECK(far(part * static_cast<float>(k) / 100) > radius - 1e-4f);
        }
    }
    std::println("lines and balls that fly: {} meet the box, the hull says the same to {:.2g} m; {} meet a stone, and are {:.2g} m off its surface then at most", met, off, stones, on);
}

// A stone that passes another one on a long way, and one that does not.
void test_on_way() {
    Chance chance;
    const Hull a = stone(chance, 24), b = stone(chance, 24);
    const auto passes = [&](float aside) { return touches_on_way(solid_of(a), {}, solid_of(b), {{50, static_cast<double>(aside), 0}, {}}, {100, 0, 0}, 0); };
    CHECK(passes(0) && passes(0.3f) && !passes(2.1f) && !passes(-2.1f));
    CHECK(thinnest(solid_of(a)) == a.thinnest() && std::abs(a.volume() - wide(volume(solid_of(a)))) < 1e-6);
}

void bench() {
    Chance chance;
    constexpr int kPairs = 400;
    for (const int corners : {8, 16, 32, 64}) {
        for (const int kind : {0, 1, 2, 3}) {
            std::vector<Hull> hulls;
            for (int i = 0; i < 2 * kPairs; ++i) {
                hulls.push_back(stone(chance, corners));
            }
            std::vector<Quat> turns;
            std::vector<Vec3> offsets;
            for (int i = 0; i < kPairs; ++i) {  // all touch, by up to 3 cm
                turns.push_back(chance.turn());
                const Vec3 way = chance.on_ball();
                float low = 0, high = 4;
                const Solid b = kind == 0 ? solid_of(hulls[static_cast<std::size_t>(2 * i + 1)]) : kind == 1 ? Solid{.half = {0.5f, 0.4f, 0.6f}} : kind == 2 ? Solid{.shape = Shape::ball, .half = {0.4f, 0, 0}} : Solid{.shape = Shape::capsule, .half = {0.2f, 0.5f, 0}};
                for (int k = 0; k < 20; ++k) {
                    const float far = (low + high) / 2;
                    (least_gap(touch(solid_of(hulls[static_cast<std::size_t>(2 * i)]), {}, b, turns.back(), way * far, 0)) < 0 ? low : high) = far;
                }
                offsets.push_back(way * (low - 0.03f * chance.some(0, 1)));
            }
            const auto time = [&](float apart) {
                constexpr int kTimes = 200;
                const auto began = std::chrono::steady_clock::now();
                int found = 0;
                for (int n = 0; n < kTimes; ++n) {
                    for (int i = 0; i < kPairs; ++i) {
                        const auto k = static_cast<std::size_t>(i);
                        const Solid b = kind == 0 ? solid_of(hulls[2 * k + 1]) : kind == 1 ? Solid{.half = {0.5f, 0.4f, 0.6f}} : kind == 2 ? Solid{.shape = Shape::ball, .half = {0.4f, 0, 0}} : Solid{.shape = Shape::capsule, .half = {0.2f, 0.5f, 0}};
                        found += touch(solid_of(hulls[2 * k]), {}, b, turns[k], offsets[k] * apart, 0.02f).count > 0 ? 1 : 0;
                    }
                }
                return std::pair{std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - began).count() / kTimes / kPairs, found / kTimes};
            };
            const auto [touching, some] = time(1);
            const auto [apart, none] = time(1.3f);
            std::println("{} corners against {}: {:.2f} us if they touch ({} of {}), {:.2f} us if not ({})", corners, std::array{"the same", "a box", "a ball", "a capsule"}[static_cast<std::size_t>(kind)], touching, some, kPairs, apart, none);
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "bench") {
        bench();
        return 0;
    }
    test_as_box();
    test_two_hulls();
    test_near();
    test_capsules();
    test_flying();
    test_on_way();
}

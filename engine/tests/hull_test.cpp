// Convex hulls: thousands of clouds of every bad kind, of which each hull has to be closed, without dents, and round all points; the same whatever the order of the
// points; solids whose weight is known; what is refused and with what words; what thinning out costs.
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <numbers>
#include <print>
#include <stdexcept>
#include <string>
#include <vector>

#include "engine/rigid/shapes/hull.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

// Of the first hulls of test_clouds, in every build of ours: see rigid_same_test.cpp. It changes only if hulls are meant to change.
constexpr std::uint64_t kSame = 0x66000413777abe34U;
constexpr int kFirst = 2'600;

double wide(float v) { return static_cast<double>(v); }
float narrow(double v) { return static_cast<float>(v); }
bool near(double a, double b, double by) { return std::abs(a - b) <= by * std::max(std::abs(a), std::abs(b)); }
std::size_t at(int i) { return static_cast<std::size_t>(i); }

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
};

float largest(const std::vector<Vec3>& points) {
    float most = 0;
    for (const Vec3 p : points) {
        most = std::max({most, std::abs(p.x), std::abs(p.y), std::abs(p.z)});
    }
    return most;
}

// Everything that makes a hull one. `points`: what it was made of.
void check(const Hull& h, const std::vector<Vec3>& points) {
    const float most = largest(points), rounding = 8 * 0x1p-23f * most, flat = 3 * 12 * 0x1p-23f * most;
    CHECK(h.corners() >= 4 && h.corners() - h.edges() + h.faces() == 2);
    std::vector<int> seen(at(h.edges()), 0), meet(at(h.corners()), 0);
    for (int f = 0; f < h.faces(); ++f) {
        const auto round = h.round(f), edges = h.round_edges(f);
        CHECK(round.size() >= 3 && edges.size() == round.size() && std::abs(length(h.out(f)) - 1) < 1e-6f);
        for (std::size_t i = 0; i < round.size(); ++i) {
            const int a = round[i], b = round[(i + 1) % round.size()], c = round[(i + 2) % round.size()];
            const Hull::Edge e = h.edge(edges[i]);
            CHECK(a < b ? e.from == a && e.to == b && e.left == f : e.from == b && e.to == a && e.right == f);
            CHECK(e.left != e.right);
            ++seen[edges[i]], ++meet[round[i]];
            CHECK(dot(h.out(f), h.corner(a)) > h.limit(f) - flat);
            const Vec3 one = h.corner(b) - h.corner(a), other = h.corner(c) - h.corner(b);
            CHECK(dot(cross(one, other), h.out(f)) > -flat * (length(one) + length(other)));
        }
        for (int i = 0; i < h.corners(); ++i) {
            CHECK(dot(h.out(f), h.corner(i)) <= h.limit(f));
        }
        for (const Vec3 p : points) {
            CHECK(dot(h.out(f), h.lies().put(p)) <= h.limit(f) + h.off() + rounding);
        }
    }
    for (int i = 0; i < h.edges(); ++i) {
        CHECK(h.corner(h.edge(i).from) != h.corner(h.edge(i).to));
    }
    CHECK(std::ranges::all_of(seen, [](int n) { return n == 2; }) && std::ranges::all_of(meet, [](int n) { return n >= 3; }));
    for (int i = 0; i < h.corners(); ++i) {
        CHECK(std::ranges::any_of(points, [&](Vec3 p) { return length(h.lies().put(p) - h.corner(i)) < rounding; }));
    }
    const auto corners = h.corner_rows();
    const auto faces = h.face_rows();
    CHECK(corners[0].size() % 8 == 0 && faces[0].size() % 8 == 0 && std::bit_cast<std::uintptr_t>(corners[0].data()) % 32 == 0 && std::bit_cast<std::uintptr_t>(faces[0].data()) % 32 == 0);
    CHECK(h.corners() == Hull::kMostCorners || corners[1].back() == h.corner(0).y);
    CHECK(faces[3].back() == h.limit(0));
}

// Its weight once more from what it shows: pyramids from its middle to each face. The middle has to be the middle, and the table without mixed parts.
void check_weight(const Hull& h) {
    std::array<double, 3> sum{};
    std::array<std::array<double, 3>, 3> second{};
    double six = 0;
    const auto row = [](Vec3 v) { return std::array<double, 3>{wide(v.x), wide(v.y), wide(v.z)}; };
    for (int f = 0; f < h.faces(); ++f) {
        const auto round = h.round(f);
        for (std::size_t i = 2; i < round.size(); ++i) {
            const auto a = row(h.corner(round[0])), b = row(h.corner(round[i - 1])), c = row(h.corner(round[i]));
            const double det = a[0] * (b[1] * c[2] - b[2] * c[1]) + a[1] * (b[2] * c[0] - b[0] * c[2]) + a[2] * (b[0] * c[1] - b[1] * c[0]);
            six += det;
            for (std::size_t k = 0; k < 3; ++k) {
                const double s = a[k] + b[k] + c[k];
                sum[k] += det * s / 24;
                for (std::size_t j = 0; j < 3; ++j) {
                    second[k][j] += det * (a[k] * a[j] + b[k] * b[j] + c[k] * c[j] + s * (a[j] + b[j] + c[j])) / 120;
                }
            }
        }
    }
    const Weight w = h.weight(1);
    const double all = second[0][0] + second[1][1] + second[2][2], reach = wide(h.reach()), loss = 1e-6 * reach / wide(h.thinnest());  // what floats can say about so thin a thing
    CHECK(near(six / 6, h.volume(), 4 * loss) && near(six / 6, wide(w.mass), 4 * loss));
    CHECK(near(all - second[0][0], wide(w.heavy.x), 8 * loss) && near(all - second[1][1], wide(w.heavy.y), 8 * loss) && near(all - second[2][2], wide(w.heavy.z), 8 * loss));
    for (std::size_t k = 0; k < 3; ++k) {
        CHECK(std::abs(sum[k]) < 4 * loss * h.volume() * reach && std::abs(second[k][(k + 1) % 3]) < 8 * loss * all);
    }
}

struct Mixed {
    std::uint64_t all = 14695981039346656037U;
    void add(std::uint64_t bits) { all = (all ^ bits) * 1099511628211U; }
    void add(float number) { add(static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(number))); }
    void add(Vec3 v) { add(v.x), add(v.y), add(v.z); }
    void add(const Hull& h) {
        for (const auto& row : h.corner_rows()) {
            std::ranges::for_each(row, [&](float v) { add(v); });
        }
        for (const auto& row : h.face_rows()) {
            std::ranges::for_each(row, [&](float v) { add(v); });
        }
        for (int i = 0; i < h.edges(); ++i) {
            add(std::uint64_t{std::bit_cast<std::uint32_t>(h.edge(i))});
        }
        for (int f = 0; f < h.faces(); ++f) {
            std::ranges::for_each(h.round(f), [&](std::uint8_t c) { add(std::uint64_t{c}); });
        }
        add(h.lies().at), add(Vec3{h.lies().turn.x, h.lies().turn.y, h.lies().turn.z}), add(h.weight(1).heavy), add(h.off()), add(std::bit_cast<std::uint64_t>(h.volume()));
    }
};
std::uint64_t mixed(const Hull& h) {
    Mixed m;
    m.add(h);
    return m.all;
}

constexpr int kKinds = 13;
// Clouds of every kind that hulls have trouble with.
std::vector<Vec3> cloud(Chance& chance, int kind) {
    std::vector<Vec3> p;
    const int many = 4 + static_cast<int>(chance.dice.next(kind < 2 ? 200 : 60));
    const Quat turn = chance.turn();
    const auto whole = [&](std::uint32_t n) { return static_cast<float>(chance.dice.next(n)); };
    const auto round = [&](int i, int n, float r, float y) {
        const double a = 2 * std::numbers::pi * i / n;
        return Vec3{r * narrow(trig::cos(a)), y, r * narrow(trig::sin(a))};
    };
    for (int i = 0; i < many; ++i) {
        switch (kind) {
            case 0: p.push_back(chance.in_box()); break;
            case 1: p.push_back(chance.on_ball()); break;
            case 2: p.push_back({whole(4), whole(4), whole(4)}); break;                                     // a lattice: nearly all in common planes, many twice
            case 3: p.push_back(turned(turn, {whole(4), whole(3), whole(5)})); break;                       // the same, and rounding throws them out of the planes
            case 4: p.push_back(turned(turn, {whole(2), whole(2), whole(2)}) + chance.in_box() * 3e-7f); break;  // a box, each corner many times and never quite the same
            case 5: p.push_back(turned(turn, {chance.some(-1, 1), chance.some(-1, 1), chance.some(-1, 1) * 0.001f})); break;      // a plate
            case 6: p.push_back(turned(turn, {chance.some(-1, 1), chance.some(-1, 1) * 0.001f, chance.some(-1, 1) * 0.002f})); break;  // a needle
            case 7: p.push_back(turned(turn, round(i / 2, (many + 1) / 2, 0.5f, i % 2 == 0 ? 0 : 1.5f))); break;  // a pillar
            case 8: p.push_back(i == 0 ? turned(turn, {0, 2, 0}) : turned(turn, round(i, many - 1, 1, 0))); break;  // a cone
            case 9: p.push_back(turned(turn, {whole(2), whole(2), whole(2)}) * (1 - 1e-6f * whole(3))); break;  // boxes in each other, closer than a float can well tell
            case 10: p.push_back(chance.on_ball() * (whole(2) == 0 ? 1.0f : 1e-3f)); break;                 // a swarm in the middle
            case 11: p.push_back(turned(turn, i % 4 == 0 ? Vec3{-1, chance.some(-1, 1), chance.some(-0.001f, 0.001f)} : Vec3{chance.some(0, 0.002f), chance.some(-1, 1), 0})); break;  // a blade, and not quite straight
            default: {  // a box whose faces are full of points that stand out a little: 0 to 1e-5
                Vec3 v = chance.in_box();
                (i % 3 == 0 ? v.x : i % 3 == 1 ? v.y : v.z) = (i % 2 == 0 ? 1.0f : -1.0f) * (1 + chance.some(0, 1e-5f));
                p.push_back(turned(turn, v));
            }
        }
    }
    const float scale = std::array{1.0f, 1.0f, 0.37f, 1e-4f, 1e4f, 30.0f}[chance.dice.next(6)];
    const Vec3 away = chance.dice.next(3) == 0 ? chance.in_box() * 5 : Vec3{};
    for (Vec3& v : p) {
        v = (v + away) * scale;
    }
    return p;
}

void test_clouds() {
    Chance chance;
    Mixed all;
    int made = 0, refused = 0, shapes = 0, most_corners = 0, with_room = 0;
    double off = 0;
    std::array<int, kKinds> no{};
    const int clouds = kWatched ? kFirst : 13'000;
    std::uint64_t first = 0;
    for (int i = 0; i < clouds; ++i) {
        const int kind = i % kKinds;
        first = i < kFirst ? 0 : i == kFirst ? all.all : first;
        std::vector<Vec3> points = cloud(chance, kind);
        if (kind == 2 || kind == 3) {  // whoever throws dice for a lattice may get a flat one
            points.push_back(points[0]);
        }
        const int most = i % 7 == 0 ? 12 : Hull::kMostCorners;
        try {
            const Hull h(points, most);
            check(h, points), check_weight(h);
            CHECK(h.corners() <= most && (h.thinned() || h.off() <= 49 * 0x1p-23f * largest(points)));
            CHECK(!h.thinned() || static_cast<int>(points.size()) > most);
            with_room += h.thinned() && h.corners() < most && h.off() > 49 * 0x1p-23f * largest(points) ? 1 : 0;
            if (!h.thinned()) {
                off = std::max(off, wide(h.off()) / wide(largest(points)));
            }
            most_corners = std::max(most_corners, h.corners());
            all.add(h), ++made;
            // The same points in another order, and some of them twice.
            std::vector<Vec3> other = points;
            other.insert(other.end(), points.begin(), points.begin() + static_cast<std::ptrdiff_t>(points.size() / 3));
            for (std::size_t k = other.size(); k > 1; --k) {
                std::swap(other[k - 1], other[chance.dice.next(static_cast<std::uint32_t>(k))]);
            }
            CHECK(mixed(Hull(other, most)) == mixed(h));
            shapes += kind == 4 && h.corners() == 8 && h.faces() == 6 ? 1 : 0;
        } catch (const std::invalid_argument& error) {
            ++refused, ++no[at(kind)];
            const std::string said = error.what();
            CHECK(said.contains("different places, and a solid needs four") || said.contains("they lie on one line, to") || said.contains("they lie in one plane, to"));
            CHECK(kind != 0 || points.size() < 6);
        }
    }
    first = clouds == kFirst ? all.all : first;
    std::println("{} clouds: {} hulls of up to {} corners, {} refused; without thinning out no point sticks out by more than {:.2g} of the largest coordinate; {} times a smeared box was six faces again; the first {} together {:#x}",
                 clouds, made, most_corners, refused, off, shapes, kFirst, first);
    std::println("refused by kind: {}; something left out although there was room for another corner: {}", no, with_room);
    CHECK(with_room <= 1);  // a blade with 11 corners of 12, at which one more always brings two
    CHECK(made > clouds * 9 / 10);
    CHECK(first == kSame);
}

std::vector<Vec3> box(Vec3 half, const Local& lies = {}) {
    std::vector<Vec3> p;
    for (int i = 0; i < 8; ++i) {
        p.push_back(lies.put({i % 2 == 0 ? -half.x : half.x, i / 2 % 2 == 0 ? -half.y : half.y, i / 4 == 0 ? -half.z : half.z}));
    }
    return p;
}

// Solids whose weight stands in every book.
void test_known() {
    Chance chance;
    const Vec3 half{0.2f, 0.5f, 0.3f};
    const Hull plain(box(half));
    const Weight should = weight_of({.half = half}, 700), got = plain.weight(700);
    CHECK(plain.corners() == 8 && plain.faces() == 6 && plain.edges() == 12 && plain.lies().turn == Quat{} && length(plain.lies().at) < 1e-15f && plain.outside() == half && plain.off() == 0);
    CHECK(near(wide(got.mass), wide(should.mass), 3e-7) && length(got.heavy - should.heavy) < 1e-6f * length(should.heavy) && plain.thinnest() == 0.2f && near(wide(plain.reach()), wide(length(half)), 1e-6));
    for (int i = 0; i < 300; ++i) {  // turned and shifted, it stays a box of six faces
        const Local lies{chance.in_box() * 3, chance.turn()};
        std::vector<Vec3> points = box(half, lies);
        const int inside = i % 20;
        for (int k = 0; k < inside; ++k) {
            points.push_back(lies.put({half.x * chance.some(-1, 1), half.y * chance.some(-1, 1), k % 2 == 0 ? half.z : half.z * chance.some(-1, 1)}));
        }
        const Hull h(points);
        CHECK(h.corners() == 8 && h.faces() == 6);
        const Vec3 heavy = h.weight(700).heavy;
        std::array<float, 3> a{heavy.x, heavy.y, heavy.z}, b{should.heavy.x, should.heavy.y, should.heavy.z};
        std::ranges::sort(a), std::ranges::sort(b);
        CHECK(near(wide(h.weight(700).mass), wide(should.mass), 1e-5) && near(wide(a[0]), wide(b[0]), 1e-5) && near(wide(a[1]), wide(b[1]), 1e-5) && near(wide(a[2]), wide(b[2]), 1e-5));
        CHECK(length(h.lies().put(lies.at)) < 1e-6f * 5 && near(wide(h.thinnest()), 0.2, 2e-5));
        const Local is = inverse(h.lies());  // where the body is, as the model sees it
        CHECK(length(is.at - lies.at) < 5e-6f);
    }
    struct Known {
        const char* name;
        std::vector<Vec3> points;
        int corners, edges, faces;
        double volume, x, y, z;  // inertia by volume, along the axes as they are
    };
    const float g = narrow(std::numbers::phi);
    std::vector<Vec3> twenty, pillar;
    for (const float a : {-1.0f, 1.0f}) {
        for (const float b : {-g, g}) {
            twenty.insert(twenty.end(), {{0, a, b}, {a, b, 0}, {b, 0, a}});
        }
    }
    constexpr int kSides = 12;
    for (int i = 0; i < 2 * kSides; ++i) {
        const double angle = 2 * std::numbers::pi * (i / 2) / kSides;
        pillar.push_back({narrow(0.5 * trig::cos(angle)), i % 2 == 0 ? -1.0f : 1.0f, narrow(0.5 * trig::sin(angle))});
    }
    const double slice = 2 * std::numbers::pi / kSides, area = kSides * 0.25 * trig::sin(slice) / 2, about = 0.25 * (2 + trig::cos(slice)) / 6;
    const double ico = 5 * (3 + std::sqrt(5.0)) / 12 * 8, edge2 = 4, icoi = edge2 * std::numbers::phi * std::numbers::phi / 10;
    const std::vector<Known> known{{"tetrahedron", {{1, 1, 1}, {1, -1, -1}, {-1, 1, -1}, {-1, -1, 1}}, 4, 6, 4, 8.0 / 3, 8.0 / 20, 8.0 / 20, 8.0 / 20},  // m a^2 / 20, a^2 = 8
                                   {"octahedron", {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}, 6, 12, 8, 4.0 / 3, 0.2, 0.2, 0.2},  // m a^2 / 10, a^2 = 2
                                   {"icosahedron", twenty, 12, 30, 20, ico, icoi, icoi, icoi},
                                   {"pillar of 12 sides", pillar, 24, 36, 14, 2 * area, about / 2 + 4.0 / 12, about, about / 2 + 4.0 / 12}};
    for (const Known& k : known) {
        const Hull h(k.points);
        const Weight w = h.weight(1);
        std::println("{}: {} corners, {} edges, {} faces, volume {:.6f} (should be {:.6f}), inertia {:.6f} {:.6f} {:.6f} by its mass ({:.6f} {:.6f} {:.6f})", k.name, h.corners(), h.edges(), h.faces(), h.volume(), k.volume,
                     w.heavy.x / w.mass, w.heavy.y / w.mass, w.heavy.z / w.mass, k.x, k.y, k.z);
        check(h, k.points), check_weight(h);
        CHECK(h.corners() == k.corners && h.edges() == k.edges && h.faces() == k.faces && near(h.volume(), k.volume, 1e-6));
        CHECK(near(wide(w.heavy.x / w.mass), k.x, 2e-6) && near(wide(w.heavy.y / w.mass), k.y, 2e-6) && near(wide(w.heavy.z / w.mass), k.z, 2e-6));
    }
}

void test_refused() {
    Chance chance;
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    std::vector<Vec3> line, slanted, sheet, leaning, one(50, Vec3{1, 2, 3});
    const Quat turn = turn_about(unit(Vec3{1, 2, 3}), 1);
    for (int i = 0; i < 100; ++i) {
        line.push_back({static_cast<float>(i), 0, 0}), slanted.push_back(turned(turn, {chance.some(-1, 1), 0, 0}));
        sheet.push_back({chance.some(-1, 1), 2, chance.some(-1, 1)}), leaning.push_back(turned(turn, {chance.some(-1, 1), 0, chance.some(-1, 1)}));
    }
    const auto scaled = [](std::vector<Vec3> p, float by) {
        std::ranges::for_each(p, [&](Vec3& v) { v = v * by; });
        return p;
    };
    const std::vector<Vec3> fine = box({1, 1, 1});
    std::vector<Vec3> bad = fine, far = fine;
    bad[5].y = nan, far[2].z = inf;
    struct Case {
        std::vector<Vec3> points;
        std::string says;
        int most = 32;
    };
    const std::vector<Vec3> hair{{0, 0, 0}, {1.2e-5f, 0, 0}, {5e-6f, 4e-10f, 0}, {5e-6f, 0, 4e-10f}};  // so thin that its inertia is below what a float holds in full
    const std::vector<Case> cases{{hair, "so thin that no float holds its inertia"}, {{}, "at 0 different places"}, {one, "at 1 different places"}, {{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}}, "at 3 different places"},
                                  {line, "on one line"}, {slanted, "on one line"}, {sheet, "in one plane"}, {leaning, "in one plane"}, {scaled(leaning, 1e-3f), "in one plane"}, {scaled(leaning, 1e4f), "in one plane"},
                                  {bad, "number 5 is at"}, {far, "number 2 is at"}, {scaled(fine, 1e-6f), "m long"}, {scaled(fine, 1e6f), "m long"}, {scaled(fine, 1e-42f), "m long"}, {scaled(fine, 1e38f), "m long"},
                                  {fine, "4 to 64 corners, not 3", 3}, {fine, "4 to 64 corners, not 65", 65}};
    for (const Case& c : cases) {
        std::string said;
        try {
            (void)Hull(c.points, c.most);
        } catch (const std::invalid_argument& error) {
            said = error.what();
        }
        if (!said.contains(c.says)) {
            std::println(stderr, "said `{}`, not `{}`", said, c.says);
        }
        CHECK(said.contains(c.says));
    }
    for (const float by : {1e-5f, 1e-3f, 1.0f, 1e4f}) {  // and what is just large enough, or thin but no sheet, is made
        check_weight(Hull(scaled(fine, by))), check_weight(Hull(scaled(box({1, 0.0001f, 0.5f}), by)));
    }
}

// A ball of 2000 points of 1 m: what fewer corners cost, and that what the hull says about it is true.
void test_thinned() {
    Chance chance;
    std::vector<Vec3> ball;
    for (int i = 0; i < 2000; ++i) {
        ball.push_back(chance.on_ball());
    }
    float before = 1;
    for (const int most : {8, 16, 32, 64}) {
        const Hull h(ball, most);
        check(h, ball);
        float sticks = 0;  // above the face that it is farthest above: never more than it is from the hull
        for (const Vec3 p : ball) {
            float high = -1;
            for (int f = 0; f < h.faces(); ++f) {
                high = std::max(high, dot(h.out(f), h.lies().put(p)) - h.limit(f));
            }
            sticks = std::max(sticks, high);
        }
        std::println("a ball of 1 m with {} corners instead of 2000: {:.1f} mm are missing at most, {:.1f} % of its volume", h.corners(), 1000 * h.off(), 100 * (1 - h.volume() / (4 * std::numbers::pi / 3)));
        CHECK(h.thinned() && h.corners() == most && h.off() < before && sticks <= h.off() + 1e-6f && h.off() < 1.5f * sticks);
        // N corners cut the ball into at least N caps, which have to cover it: so not even the best N come nearer than 2 / N.
        CHECK(h.off() < 2.2f * 2 / static_cast<float>(most));
        before = h.off();
    }
}

void bench() {
    Chance chance;
    for (const int many : {8, 32, 200, 2000, 100'000}) {
        std::vector<Vec3> p;
        for (int i = 0; i < many; ++i) {
            p.push_back(chance.on_ball());
        }
        const int times = many > 1000 ? 5 : 500;
        const auto began = std::chrono::steady_clock::now();
        for (int i = 0; i < times; ++i) {
            CHECK(Hull(p).corners() > 3);
        }
        std::println("{} points: {:.1f} us", many, std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - began).count() / times);
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "bench") {
        bench();
        return 0;
    }
    test_known();
    test_refused();
    test_thinned();
    test_clouds();
}

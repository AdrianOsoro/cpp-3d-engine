// What things weigh and how hard they are to turn: the formulas of our solids against sums over small cells, a weight of their own against textbooks, what is refused
// and with what words, and how loaded things spin, roll and go round, against theory.
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <numbers>
#include <print>
#include <stdexcept>
#include <string>
#include <vector>

#include "engine/rigid/shapes/weight.hpp"
#include "engine/rigid/world/world.hpp"
#include "engine/tests/check.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr double kPi = std::numbers::pi, kG = 9.81;
double wide(float v) { return static_cast<double>(v); }
float narrow(double v) { return static_cast<float>(v); }
bool near(double a, double b, double by) { return std::abs(a - b) <= by * std::max(std::abs(a), std::abs(b)); }
Mat3 turned_table(Vec3 main, Quat turn) { return matrix(turn) * scaling(main) * flipped(matrix(turn)); }

// The formulas against a sum over small cells of the same solid.
void test_formulas() {
    const auto inside = [](const Solid& s, double x, double y, double z) {
        if (s.shape == Shape::box) {
            return true;
        }
        const double beyond = s.shape == Shape::capsule ? std::max(std::abs(y) - wide(s.half.y), 0.0) : std::abs(y);
        return x * x + beyond * beyond + z * z <= wide(s.half.x) * wide(s.half.x);
    };
    for (const Solid& s : {Solid{.half = {0.3f, 0.5f, 0.8f}}, Solid{.shape = Shape::ball, .half = {0.7f, 0, 0}}, Solid{.shape = Shape::capsule, .half = {0.3f, 0.6f, 0}}}) {
        const Vec3 h = outside(s);
        constexpr int kCells = 120;
        const double dx = 2 * wide(h.x) / kCells, dy = 2 * wide(h.y) / kCells, dz = 2 * wide(h.z) / kCells, cell = 700 * dx * dy * dz;
        double mass = 0, xx = 0, yy = 0, zz = 0;
        for (int i = 0; i < kCells * kCells * kCells; ++i) {
            const double x = (i % kCells + 0.5) * dx - wide(h.x), y = (i / kCells % kCells + 0.5) * dy - wide(h.y), z = (i / kCells / kCells + 0.5) * dz - wide(h.z);
            if (inside(s, x, y, z)) {
                mass += cell, xx += cell * x * x, yy += cell * y * y, zz += cell * z * z;
            }
        }
        const Weight w = weight_of(s, 700);
        CHECK(near(wide(w.mass), mass, 1e-3) && near(wide(w.heavy.x), yy + zz, 2e-3) && near(wide(w.heavy.y), xx + zz, 2e-3) && near(wide(w.heavy.z), xx + yy, 2e-3));
    }
}

// Solids from textbooks, turned anyhow: the same main inertias come back, about the axes along which they lay.
void test_tables() {
    const double m = 12, r = 0.3, h = 0.8;
    struct Known {
        const char* name;
        double x, y, z;
    };
    const std::array<Known, 6> known{{{"cylinder", m * (3 * r * r + h * h) / 12, m * r * r / 2, m * (3 * r * r + h * h) / 12},
                                      {"cone", 3 * m * (4 * r * r + h * h) / 80, 3 * m * r * r / 10, 3 * m * (4 * r * r + h * h) / 80},
                                      {"hollow ball", 2 * m * r * r / 3, 2 * m * r * r / 3, 2 * m * r * r / 3},
                                      {"thin plate", m * h * h / 12, m * (r * r + h * h) / 12, m * r * r / 12},  // as much as the two others: still allowed
                                      {"thin ring", m * r * r / 2, m * r * r, m * r * r / 2},
                                      {"brick", m * (h * h + 1) / 12, m * (r * r + 1) / 12, m * (r * r + h * h) / 12}}};
    for (const Known& k : known) {
        for (int i = 0; i < 50; ++i) {
            const Vec3 main{narrow(k.x), narrow(k.y), narrow(k.z)};
            const Quat turn = i == 0 ? Quat{} : turn_about(unit(Vec3{1, narrow(i * 0.3 - 7), narrow(std::cos(i))}), narrow(i * 0.13));
            const Mat3 table = turned_table(main, turn);
            const Heavy own = checked({narrow(m), {1, 2, 3}, table});
            CHECK(own.weight.mass == narrow(m) && own.at.at == (Vec3{1, 2, 3}));
            const Mat3 again = turned_table(own.weight.heavy, own.at.turn);
            for (std::size_t row = 0; row < 3; ++row) {
                CHECK(length(again.row[row] - table.row[row]) < 2e-6f * narrow(k.x + k.y + k.z));
            }
            const Vec3 got = own.weight.heavy;
            CHECK(near(wide(got.x) * wide(got.y) * wide(got.z), k.x * k.y * k.z, 1e-5) && near(wide(got.x + got.y + got.z), k.x + k.y + k.z, 1e-6));
        }
    }
}

void test_refused() {
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    const Mat3 fine = scaling({1, 1, 1});
    Mat3 odd = fine;
    odd.row[0].y = 0.2f;
    Mat3 none = fine;
    none.row[1].z = nan;
    Mat3 mixed = fine;  // its main inertias are -1, 1 and 3
    mixed.row[0].y = mixed.row[1].x = 2;
    struct Case {
        OwnWeight own;
        std::string says;
    };
    const std::vector<Case> cases{{{0, {}, fine}, "its mass is 0 kg"},
                                  {{-3, {}, fine}, "its mass is -3 kg"},
                                  {{nan, {}, fine}, "its mass is nan kg"},
                                  {{inf, {}, fine}, "its mass is inf kg"},
                                  {{1e-40f, {}, fine}, "its mass is"},
                                  {{1, {0, inf, 0}, fine}, "its middle is at 0 inf 0"},
                                  {{1, {}, none}, "row 1 of its inertia is 0 1 nan"},
                                  {{1, {}, odd}, "in row 0, column 1, but 0 in row 1, column 0"},
                                  {OwnWeight{}, "its mass is 0 kg"},
                                  {{1, {}, OwnWeight{}.inertia}, "one of its own axes is 0 kg m2"},
                                  {{1, {}, scaling({1, -1, 1})}, "one of its own axes is -1 kg m2"},
                                  {{1, {}, mixed}, "one of its own axes is -1"},
                                  {{1, {}, scaling({1, 2.001f, 1})}, "more than the two others together"},
                                  {{1, {}, turned_table({1, 1, 2.01f}, turn_about(unit(Vec3{1, 2, 3}), 1))}, "more than the two others together"}};
    for (const Case& c : cases) {
        World world;
        std::string said;
        try {
            world.add({.solid = {}, .where = {}, .weight = c.own});
        } catch (const std::invalid_argument& error) {
            said = error.what();
        }
        if (!said.contains(c.says)) {
            std::println(stderr, "said `{}`, not `{}`", said, c.says);
        }
        CHECK(said.contains(c.says) && world.bodies() == 0);
        const std::array<Setup, 2> two{Setup{}, Setup{.solid = {}, .where = {}, .weight = c.own}};
        CHECK(throws<std::invalid_argument>([&] { world.add_whole(two); }) && world.bodies() == 0);
    }
    World world;
    CHECK(throws<std::invalid_argument>([&] { world.add({.solid = {}, .where = {}, .ground = std::make_shared<const Ground>(std::vector<Vec3>{}, std::vector<std::uint32_t>{}), .weight = OwnWeight{1, {}, fine}}); }));
}

// A weight that says what the density says changes nothing, to the last bit; one that lies elsewhere or is turned leaves place and speed as they were given.
void test_same_as_density() {
    World plain, given;
    std::vector<BodyId> one, other;
    for (World* world : {&plain, &given}) {
        world->add({.solid = {.half = {10, 1, 10}}, .where = {{0, -1, 0}, {}}, .density = 0});
    }
    for (int i = 0; i < 30; ++i) {
        const Solid solid = i % 3 == 0 ? Solid{.half = {0.2f, 0.3f, 0.5f}} : i % 3 == 1 ? Solid{.shape = Shape::ball, .half = {0.3f, 0, 0}} : Solid{.shape = Shape::capsule, .half = {0.2f, 0.3f, 0}};
        Setup s{.solid = solid, .where = {{0.1 * (i % 4), 1 + 0.7 * i, 0.15 * (i % 3)}, turn_about({0, 0, 1}, narrow(i))}, .spin = {1, 2, 3}, .density = 400};
        one.push_back(plain.add(s));
        const Weight w = weight_of(solid, 400);
        s.density = 0, s.weight = OwnWeight{w.mass, {}, scaling(w.heavy)};
        other.push_back(given.add(s));
    }
    for (int i = 0; i < 300; ++i) {
        plain.step(1.0f / 60), given.step(1.0f / 60);
    }
    for (std::size_t i = 0; i < one.size(); ++i) {
        CHECK(plain.where(one[i]).at == given.where(other[i]).at && plain.where(one[i]).turn == given.where(other[i]).turn && plain.spin(one[i]) == given.spin(other[i]));
    }
}

// A stick with its weight near one end, thrown while it spins: the middle of its weight goes straight, the solid goes round it.
void test_elsewhere() {
    World world{{.gravity = {}, .exact = true}};
    const Quat turn = turn_about(unit(Vec3{1, 2, 3}), 1);
    const Vec3 middle{0.1f, 0.4f, -0.05f}, spin{0, 0, 4}, velocity{1, 2, 3};
    const BodyId id = world.add({.solid = {.half = {0.1f, 0.5f, 0.1f}}, .where = {{5, 6, 7}, turn}, .velocity = velocity, .spin = spin, .weight = OwnWeight{3, middle, scaling({0.2f, 0.2f, 0.2f})}});
    CHECK(world.bodies() == 1 && length(world.where(id).at - Place{5, 6, 7}) < 1e-6f && length(world.velocity(id) - velocity) < 1e-5f && world.spin(id) == spin && near(wide(world.mass(id)), 3, 1e-6));
    CHECK(std::abs(dot(world.where(id).turn, turn)) > 0.999999f);
    const Place from = world.where(id).put(middle);
    const Vec3 goes = velocity + cross(spin, turned(turn, middle));
    for (int i = 0; i < 240; ++i) {
        world.step(1.0f / 120);
    }
    CHECK(length(world.where(id).put(middle) - (from + goes * 2)) < 1e-4f);
    world.push(id, {0, 3, 0}, turned(world.where(id).turn, middle));  // through the middle of its weight it turns nothing
    CHECK(length(world.spin(id) - spin) < 1e-4f);
    const Vec3 about = world.angular_momentum(id);
    CHECK(length(about - spin * 0.2f) < 1e-4f);
    CHECK(world.remove(id) && world.bodies() == 0 && !world.alive(id) && !world.remove(id));
}

// A loaded ball that flies: its axis goes round the momentum, which stays, with L / I1 (Landau and Lifshitz, Mechanics, section 33).
void test_loaded_ball() {
    World world{{.gravity = {}, .exact = true}};
    const float across = 0.3f, own = 0.5f;
    const Vec3 spin{2, 6, 0};
    const BodyId id = world.add({.solid = {.shape = Shape::ball, .half = {0.5f, 0, 0}}, .where = {}, .spin = spin, .weight = OwnWeight{4, {}, scaling({across, own, across})}});
    const Vec3 momentum{across * spin.x, own * spin.y, 0};
    const Vec3 about = unit(momentum);
    const double rate = wide(length(momentum)) / wide(across);
    const auto axis = [&] { return turned(world.where(id).turn, {0, 1, 0}); };
    const Vec3 began = axis();
    for (int i = 0; i < 480; ++i) {
        world.step(1.0f / 240);
    }
    const Vec3 should = turned(turn_about(about, narrow(std::fmod(rate * 2, 2 * kPi))), began);
    std::println("loaded ball: after {:.2f} rounds its axis is {:.4f} from where it should be", rate / kPi, length(axis() - should));
    CHECK(length(axis() - should) < 0.02f && length(world.angular_momentum(id) - momentum) < 1e-3f);
}

// A ball with its weight low down rocks on the floor without slipping: w^2 = m g d / (I + m (r - d)^2), d is how far its weight lies below its middle.
void test_tumbler() {
    World world{{.exact = true}};
    const double r = 0.5, d = 0.2, mass = 50, own = 4;
    world.add({.solid = {.half = {10, 1, 10}}, .where = {{0, -1, 0}, {}}, .density = 0, .friction = 1});
    const BodyId id = world.add({.solid = {.shape = Shape::ball, .half = {narrow(r), 0, 0}}, .where = {{0, r, 0}, turn_about({0, 0, 1}, 0.1f)}, .friction = 1, .rolling = 0,
                                 .weight = OwnWeight{narrow(mass), {0, narrow(-d), 0}, scaling({narrow(own), narrow(own), narrow(own)})}});
    const double should = 2 * kPi / std::sqrt(mass * kG * d / (own + mass * (r - d) * (r - d)));
    double before = 1, first = -1, last = -1;
    int times = 0;
    for (int i = 0; i < 240 * 10; ++i) {
        world.step(1.0f / 240);
        const double now = -wide(turned(world.where(id).turn, {0, 1, 0}).x);
        if (before * now < 0) {
            last = (i + 1 - now / (now - before)) / 240, first = first < 0 ? last : first, ++times;
        }
        before = now;
    }
    const double took = 2 * (last - first) / (times - 1);
    std::println("tumbler: a swing takes {:.4f} s, should be {:.4f}", took, should);
    CHECK(times > 8 && near(took, should, 0.01));
}

// A top on its point, of which only the point is a solid: I w P - I0 P^2 cos(t) = M g z, as in measured_motion_test, where the same top is a plate.
void test_top() {
    const double high = 0.04, own = 0.00125, across = 0.0006333, about_tip = across + high * high, lean = kPi / 6;
    for (const double spin : {100.0, 300.0}) {
        const double a = about_tip * std::cos(lean), b = own * spin, c = kG * high, round = (b - std::sqrt(b * b - 4 * a * c)) / (2 * a);
        World world{{.exact = true}};
        const Quat turn = turn_about({0, 0, 1}, narrow(lean));
        const Vec3 up = turned(turn, {0, 1, 0});
        const BodyId floor = world.add({.solid = {}, .where = {{0, -2, 0}, {}}, .density = 0});
        const BodyId id = world.add({.solid = {.shape = Shape::ball, .half = {0.01f, 0, 0}}, .where = {{}, turn}, .spin = up * narrow(spin - round * std::cos(lean)) + Vec3{0, narrow(round), 0},
                                     .weight = OwnWeight{1, {0, narrow(high), 0}, scaling({narrow(across), narrow(own), narrow(across)})}});
        world.connect({.kind = JointKind::ball, .a = floor, .b = id, .at = {}});
        double all = 0;
        Vec3 before = up;
        for (int i = 0; i < 240 * 5; ++i) {
            world.step(1.0f / 240);
            const Vec3 now = turned(world.where(id).turn, {0, 1, 0});
            all += std::atan2(wide(before.z * now.x - before.x * now.z), wide(before.x * now.x + before.z * now.z));
            before = now;
        }
        std::println("top with {} rad/s: goes round with {:.4f} rad/s, should be {:.4f}; leans {:.3f}, began with {:.3f}", spin, all / 5, round, std::acos(wide(before.y)), lean);
        CHECK(near(all / 5, round, 0.01) && std::abs(std::acos(wide(before.y)) - lean) < 0.01);
    }
}

// A whole of parts with weights of their own weighs what the same parts of even stuff do.
void test_whole() {
    const Solid head{.half = {0.1f, 0.1f, 0.3f}}, handle{.half = {0.03f, 0.5f, 0.03f}};
    const auto hammer = [&](bool own) {
        World world{{.gravity = {}, .exact = true}};
        std::array<Setup, 2> parts{Setup{.solid = head, .where = {{0, 0.5, 0}, turn_about({0, 1, 0}, 0.3f)}, .density = 7800}, Setup{.solid = handle, .where = {}, .density = 600}};
        for (Setup& s : parts) {
            if (own) {
                const Weight w = weight_of(s.solid, s.density);
                s.density = 0, s.weight = OwnWeight{w.mass, {}, scaling(w.heavy)};
            }
        }
        const BodyId id = world.add_whole(parts, {1, 0, 0}, {3, 2, 1});
        for (int i = 0; i < 60; ++i) {
            world.step(1.0f / 60);
        }
        return std::pair(world.mass(id), world.where(world.limb(id, 0)));
    };
    const auto [mass, where] = hammer(false);
    const auto [own_mass, own_where] = hammer(true);
    CHECK(mass == own_mass && where.at == own_where.at && where.turn == own_where.turn);
}

}  // namespace

int main() {
    test_formulas();
    test_tables();
    test_refused();
    test_same_as_density();
    test_elsewhere();
    test_loaded_ball();
    test_tumbler();
    test_top();
    test_whole();
}

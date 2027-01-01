// What slides, rolls, bounces, swings, tumbles and tips over, against formulas that are exact and against what was measured. The sources stand beside the values.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <initializer_list>
#include <numbers>
#include <print>
#include <tuple>

#include "engine/rigid/world/world.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/measured.hpp"
#include "engine/tests/parts.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr double kG = 9.81, kPi = std::numbers::pi;

double as_double(float v) { return static_cast<double>(v); }
float as_float(double v) { return static_cast<float>(v); }

struct Run {
    World& world;
    BodyId body;
    float step;
    void on(double seconds) const {
        for (int i = 0, n = static_cast<int>(std::lround(seconds / as_double(step))); i < n; ++i) {
            world.wake(body);  // nothing may fall asleep here
            world.step(step);
        }
    }
};

// Down a slope of `angle`: how fast it gets faster, from the first half second to the next one.
double down_slope(const Solid& solid, double angle, double friction, int rate) {
    const Quat turn = turn_about({0, 0, 1}, as_float(-angle));
    World world;
    Setup ground{.solid = {.half = {60, 0.5f, 5}}, .where = {{}, turn}, .density = 0, .friction = as_float(friction)};
    world.add(ground);
    const float high = solid.shape == Shape::box ? solid.half.y : solid.half.x;
    const Quat lies = solid.shape == Shape::capsule ? turn_about({1, 0, 0}, as_float(kPi / 2)) : Quat{};
    const BodyId id = world.add({.solid = solid, .where = {Place{} + turned(turn, {-20, 0.5f + high, 0}), turn * lies}, .friction = as_float(friction), .rolling = 0});
    const Vec3 down = turned(turn, {1, 0, 0});
    const Run run{world, id, 1 / static_cast<float>(rate)};
    run.on(0.5);
    const double before = as_double(dot(world.velocity(id), down));
    run.on(1);
    return as_double(dot(world.velocity(id), down)) - before;
}

// A block stays as long as tan(angle) < friction and else gets faster by g (sin - friction cos): OpenStax, University Physics 1, chapters 6.2 and 11.1,
// https://openstax.org/books/university-physics-volume-1/pages/11-1-rolling-motion
void test_slope() {
    bool good = true;
    const double angle = kPi / 6, steep = std::tan(angle);
    for (const double part : {0.0, 0.5, 0.9, 0.98, 1.02}) {
        const double truth = part > 1 ? 0 : kG * (std::sin(angle) - part * steep * std::cos(angle));
        good &= measured::row(std::format("block at 30 degrees, friction {:.2f} of the slope, m/s2", part), truth, measured::at_each_rate([&](int rate) { return down_slope({.half = {0.5f, 0.5f, 0.5f}}, angle, part * steep, rate); }), 0.005 * kG * std::sin(angle));
    }
    CHECK(good);
}

// What rolls gets faster by g sin / (1 + I / (m r^2)), and does so without slipping if the friction is at least tan / (1 + m r^2 / I). Source as above.
void test_rolling() {
    bool good = true;
    const double angle = kPi / 6;
    const Solid ball{.shape = Shape::ball, .half = {0.25f, 0, 0}}, roller{.shape = Shape::capsule, .half = {0.25f, 0.5f, 0}};
    const double middle = 2 * 0.5, ends = 4.0 / 3 * 0.25;  // of the capsule: the volume of a cylinder and of a ball, both by pi r^2
    for (const auto& [name, solid, inertia] : {std::tuple{"ball", ball, 0.4}, std::tuple{"capsule on its side", roller, (middle / 2 + ends * 0.4) / (middle + ends)}}) {
        const double least = std::tan(angle) / (1 + 1 / inertia);
        for (const double part : {0.5, 0.95, 1.05, 3.0}) {
            const double truth = part > 1 ? kG * std::sin(angle) / (1 + inertia) : kG * (std::sin(angle) - part * least * std::cos(angle));
            good &= measured::row(std::format("{}, friction {:.2f} of what it needs to roll, m/s2", name, part), truth, measured::at_each_rate([&](int rate) { return down_slope(solid, angle, part * least, rate); }), 0.005 * truth);
        }
    }
    CHECK(good);
}

// A tennis ball that falls 254 cm comes back to 135 to 147 cm, both measured to its lower side: International Tennis Federation, approval of balls 2026,
// https://www.itftennis.com/media/14859/2026-itf-ball-approval-procedures.pdf. That is a bounce of 0.729 to 0.761; here it is 0.745.
void test_bounce() {
    const double half = 0.033;
    const auto up_again = [&](int rate) {
        World world;
        world.add({.solid = {.half = {5, 0.5f, 5}}, .where = {{0, -0.5, 0}, {}}, .density = 0});
        const BodyId ball = world.add({.solid = {.shape = Shape::ball, .half = {as_float(half), 0, 0}}, .where = {{0, 2.54 + half, 0}, {}}, .density = 380, .bounce = 0.745f});
        double top = 0;
        bool hit = false;
        for (int i = 0; i < rate * 3 / 2; ++i) {
            world.step(1 / static_cast<float>(rate));
            hit = hit || world.velocity(ball).y > 0;
            top = hit ? std::max(top, world.where(ball).at.y - half) : 0;
        }
        return top;
    };
    CHECK(measured::row("tennis ball from 2.54 m, comes back to, m", 1.41, measured::at_each_rate(up_again), 0.06));
}

// How long a swing takes: T / T0 = 2 K(sin(A / 2)) / pi, where K is the complete elliptic integral (https://dlmf.nist.gov/22.19). By the arithmetic-geometric mean
// (https://dlmf.nist.gov/19.8) that is 1 / M(1, cos(A / 2)).
double wide_swing(double angle) {
    double a = 1, b = std::cos(angle / 2);
    for (int i = 0; i < 8; ++i) {
        const double mean = (a + b) / 2;
        b = std::sqrt(a * b), a = mean;
    }
    return 1 / a;
}

bool swings_from(std::initializer_list<int> all) {
    CHECK(std::abs(wide_swing(kPi / 2) - 1.18034) < 1e-4);  // as every table has it
    bool good = true;
    for (const int degrees : all) {
        const double angle = degrees * kPi / 180, half = 0.1, normal = 2 * kPi * std::sqrt((1 + 0.4 * half * half) / kG);
        const auto swing = [&](int rate) {
            World world;
            const BodyId nail = world.add({.solid = {}, .where = {{0, 2, 0}, {}}, .density = 0});
            const BodyId ball = world.add({.solid = {.shape = Shape::ball, .half = {as_float(half), 0, 0}}, .where = {{std::sin(angle), 2 - std::cos(angle), 0}, turn_about({0, 0, 1}, as_float(angle))}});
            JointSetup s{.kind = JointKind::hinge, .a = nail, .b = ball, .at = {0, 2, 0}};
            s.axis = {0, 0, 1};
            world.connect(s);
            const Run run{world, ball, 1 / static_cast<float>(rate)};
            const auto now = [&] { return std::atan2(world.where(ball).at.x, 2 - world.where(ball).at.y); };
            double before = now(), first = -1, last = 0;
            int swings = -1;
            for (int i = 0; swings < 5; ++i) {
                run.on(as_double(run.step));
                const double is = now();
                if (before < 0 && is >= 0) {
                    last = (i + 1 - is / (is - before)) / rate;
                    first = first < 0 ? last : first;
                    ++swings;
                }
                before = is;
            }
            return (last - first) / swings / normal;  // while it is still as wide as at first
        };
        const double truth = wide_swing(angle);
        good &= measured::row(std::format("pendulum from {} degrees, a swing against a small one", degrees), truth, measured::at_each_rate(swing), 0.005 * truth);
    }
    return good;
}
void test_pendulum() { CHECK(swings_from({10, 45, 90})); }
void test_wide_pendulum() { CHECK(swings_from({135})); }

// After 100 swings a pendulum without friction is as wide as at first. Only reported, and that it never gets wider.
void test_pendulum_keeps() {
    bool good = true;
    const double angle = kPi / 4;
    const auto kept = [&](int rate) {
        World world;
        const BodyId nail = world.add({.solid = {}, .where = {{0, 2, 0}, {}}, .density = 0});
        const BodyId ball = world.add({.solid = {.shape = Shape::ball, .half = {0.1f, 0, 0}}, .where = {{std::sin(angle), 2 - std::cos(angle), 0}, turn_about({0, 0, 1}, as_float(angle))}});
        JointSetup s{.kind = JointKind::hinge, .a = nail, .b = ball, .at = {0, 2, 0}};
        s.axis = {0, 0, 1};
        world.connect(s);
        const Run run{world, ball, 1 / static_cast<float>(rate)};
        run.on(209);
        double widest = 0;
        for (int i = 0; i < 3 * rate; ++i) {
            run.on(as_double(run.step));
            widest = std::max(widest, std::atan2(world.where(ball).at.x, 2 - world.where(ball).at.y));
        }
        return widest / angle;
    };
    const auto all = measured::at_each_rate(kept);
    good &= measured::row("pendulum from 45 degrees, width after 100 swings", 1, all, 0.02);
    CHECK(good && all[measured::kCounts] < 1.001);
}

// A box that turns about its middle axis turns over, again and again. Euler's equations give Jacobi's functions of period 4K, and so a turning over every 2K:
// Brizard, https://arxiv.org/abs/0711.4064. For 2 x 0.8 x 0.2 m with (0.1, 5, 0) radians a second about its axes, from the easiest to the hardest, every 2.6248 s.
void test_middle_axis() {
    const auto turns_over = [](int rate) {
        World world({.gravity = {}});
        const BodyId box = world.add({.solid = {.half = {1, 0.4f, 0.1f}}, .where = {}, .spin = {0.1f, 5, 0}});
        const Run run{world, box, 1 / static_cast<float>(rate)};
        double before = 5, first = -1, last = 0;
        int times = 0;
        for (int i = 0; times < 5 && i < 20 * rate; ++i) {
            run.on(as_double(run.step));
            const double now = as_double(turned(back(world.where(box).turn), world.spin(box)).y);
            if (before * now < 0) {
                last = (i + 1 - now / (now - before)) / rate;
                first = first < 0 ? last : first, ++times;
            }
            before = now;
        }
        return (last - first) / (times - 1);
    };
    CHECK(measured::row("box about its middle axis, turns over every, s", 2.6248, measured::at_each_rate(turns_over), 0.026248));
}

// A top on its point, a plate of 10 x 10 x 2 cm whose middle is 4 cm above it. Leaning by t it goes round with P, where I w P - I0 P^2 cos(t) = M g z: w is its spin
// about its own axis, I the inertia about that, I0 about its point across. MIT 16.07, lecture 30, equation 34,
// https://ocw.mit.edu/courses/16-07-dynamics-fall-2009/99f271d601bb3d9d04e8b8ce0c73cb7a_MIT16_07F09_Lec30.pdf
struct Top {
    static constexpr double kHigh = 0.04, kOwn = 2 * 0.05 * 0.05 / 3, kAcross = (0.05 * 0.05 + 0.01 * 0.01) / 3 + kHigh * kHigh;  // by its mass
    World world;
    BodyId id{};
    Top(double lean, double spin, double round) {
        const Quat turn = turn_about({0, 0, 1}, as_float(lean));
        const BodyId floor = world.add({.solid = {}, .where = {{0, -2, 0}, {}}, .density = 0});
        const Vec3 up = turned(turn, {0, 1, 0});
        const Vec3 turns = up * as_float(spin) + (Vec3{0, 1, 0} - up * as_float(std::cos(lean))) * as_float(round);
        id = world.add({.solid = {.half = {0.05f, 0.01f, 0.05f}}, .where = {Place{} + up * as_float(kHigh), turn}, .velocity = cross(turns, up * as_float(kHigh)), .spin = turns});
        world.connect({.kind = JointKind::ball, .a = floor, .b = id, .at = {}});
    }
    Vec3 axis() const { return turned(world.where(id).turn, {0, 1, 0}); }
};

void test_top() {
    bool good = true;
    for (const double spin : {100.0, 300.0}) {
        const double lean = kPi / 6, a = Top::kAcross * std::cos(lean), b = Top::kOwn * spin, c = kG * Top::kHigh;
        const double round = (b - std::sqrt(b * b - 4 * a * c)) / (2 * a);
        const auto goes_round = [&](int rate) {
            Top top(lean, spin, round);
            const Run run{top.world, top.id, 1 / static_cast<float>(rate)};
            double all = 0;
            Vec3 before = top.axis();
            for (int i = 0; i < rate * 5; ++i) {
                run.on(as_double(run.step));
                const Vec3 now = top.axis();
                all += std::atan2(as_double(before.z * now.x - before.x * now.z), as_double(before.x * now.x + before.z * now.z));
                before = now;
            }
            return all / 5;
        };
        good &= measured::row(std::format("top with {} radians a second at 30 degrees, goes round, rad/s", spin), round, measured::at_each_rate(goes_round), 0.01 * round);
    }
    CHECK(good);
}

// Upright it stands from (I w)^2 = 4 I0 M g z on: Tafur, University of Central Florida, https://physics.ucf.edu/~tafur/data/documents/top_17.pdf
void test_sleeping_top() {
    bool good = true;
    const double least = std::sqrt(4 * Top::kAcross * kG * Top::kHigh) / Top::kOwn;
    for (const double part : {0.95, 1.05}) {
        const auto leans = [&](int rate) {
            Top top(0.001, least * part, 0);
            const Run run{top.world, top.id, 1 / static_cast<float>(rate)};
            double most = 0;
            for (int i = 0; i < rate * 10; ++i) {
                run.on(as_double(run.step));
                most = std::max(most, std::acos(std::clamp(as_double(top.axis().y), -1.0, 1.0)));
            }
            return most > 0.1 ? 1.0 : 0.0;
        };
        good &= measured::row(std::format("upright top with {:.2f} of {:.2f} rad/s, falls within 10 s", part, least), part < 1 ? 1 : 0, measured::at_each_rate(leans), 0);
    }
    CHECK(good);
}

// A brick of 0.2 x 1 m that leans on one edge. Within a = atan(0.2) it comes back, beyond it falls; let go at a / 2 it strikes the floor after the time that
// its equation of motion gives, t'' = -p^2 sin(a - t) with p^2 = 3 g / 4 R: Makris and Konstantinidis, PEER 2001/07,
// https://peer.berkeley.edu/sites/default/files/0107_n.makris_d._konstantinidis.pdf (with the sine as it is; for a slender one acosh(2) / p).
void test_brick() {
    const double wide = 0.1, high = 0.5, most = std::atan(wide / high), far = std::hypot(wide, high), pp = 3 * kG / (4 * far);
    double lean = most / 2, speed = 0, truth = 0;
    for (constexpr double kPart = 1e-6; lean > 0; truth += kPart) {
        speed -= pp * std::sin(most - lean) * kPart, lean += speed * kPart;
    }
    CHECK(std::abs(truth - 0.3471) < 1e-4);
    const auto strikes = [&](double from, int rate) {  // after so many seconds, or never
        World world;
        world.add({.solid = {.half = {5, 0.5f, 5}}, .where = {{0, -0.5, 0}, {}}, .density = 0, .friction = 2});
        const Quat turn = turn_about({0, 0, 1}, as_float(from));  // about its left edge, which lies in the middle of the world
        const BodyId brick = world.add({.solid = {.half = {as_float(wide), as_float(high), 0.2f}}, .where = {Place{} + turned(turn, {as_float(wide), as_float(high), 0}), turn}, .friction = 2});
        const Run run{world, brick, 1 / static_cast<float>(rate)};
        double before = from;
        for (int i = 0; i < 4 * rate; ++i) {
            run.on(as_double(run.step));
            const Vec3 up = turned(world.where(brick).turn, {0, 1, 0});
            const double now = std::atan2(as_double(-up.x), as_double(up.y));
            if (now <= 0) {
                return (i + before / (before - now)) / rate;
            }
            if (now > 1) {
                return -1.0;
            }
            before = now;
        }
        return -1.0;
    };
    bool good = measured::row("brick let go at half of its angle, strikes the floor after, s", truth, measured::at_each_rate([&](int rate) { return strikes(most / 2, rate); }), 0.01 * truth);
    for (const double part : {0.98, 1.02}) {
        good &= measured::row(std::format("brick let go at {:.2f} of its angle, comes back", part), part < 1 ? 1 : 0, measured::at_each_rate([&](int rate) { return strikes(part * most, rate) > 0 ? 1.0 : 0.0; }), 0);
    }
    CHECK(good);
}

constexpr Part kParts[] = {{"slope", test_slope},   {"rolling", test_rolling},         {"bounce", test_bounce}, {"pendulum", test_pendulum}, {"wide_pendulum", test_wide_pendulum}, {"pendulum_keeps", test_pendulum_keeps}, {"middle_axis", test_middle_axis},
                           {"top", test_top}, {"sleeping_top", test_sleeping_top}, {"brick", test_brick}};

}  // namespace

int main(int argc, char** argv) { run_parts(kParts, argc, argv); }

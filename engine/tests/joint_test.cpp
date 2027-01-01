// Joints against formulas: pendulums, springs, motors, limits; ropes, chains and beams under load; what breaks; the same on any number of threads.
#include <algorithm>
#include <cmath>
#include <numbers>
#include <print>
#include <stdexcept>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/rigid/world/world.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60;
constexpr double kPi = std::numbers::pi, kGravity = 9.81;

BodyId box(World& world, Place at, Vec3 half, float density = 500, Quat turn = {}) {
    Setup s;
    s.solid.half = half, s.where = {at, turn}, s.density = density;
    return world.add(s);
}
BodyId wall(World& world, Place at) { return box(world, at, {0.1f, 0.1f, 0.1f}, 0); }

// A rod on a hinge: its swing takes 2 pi sqrt(I / (m g d)) and a little more for a wide one, and it keeps its height.
void test_pendulum() {
    for (const double from : {0.0, 300'000.0}) {
        const Place nail{from, 5, -from};
        World world;
        const BodyId fixed = wall(world, nail);
        const float tilt = 0.2f;
        const Quat turn = turn_about({0, 0, 1}, tilt);
        const BodyId rod = box(world, nail + turned(turn, {0, -1, 0}), {0.05f, 1, 0.05f}, 500, turn);
        JointSetup s{.kind = JointKind::hinge, .a = fixed, .b = rod, .at = nail};
        s.axis = {0, 0, 1};
        const JointId hinge = world.connect(s);
        const double about = (0.05 * 0.05 + 1.0) / 3 + 1, period = 2 * kPi * std::sqrt(about / kGravity) * (1 + 0.2 * 0.2 / 16);
        double last = 0, first_pass = -1, passes = 0, widest = 0, off = 0;
        float before = tilt;  // from the lowest point
        for (int i = 1; i <= 60 * 60; ++i) {
            world.step(kStep);
            const float now = world.measure(hinge) + tilt;
            if (before < 0 && now >= 0) {
                last = i - static_cast<double>(now / (now - before));
                first_pass = first_pass < 0 ? last : first_pass, ++passes;
            }
            before = now;
            widest = i > 60 * 55 ? std::max(widest, static_cast<double>(std::abs(now))) : widest;
            off = std::max(off, static_cast<double>(length(world.where(rod).at + turned(world.where(rod).turn, {0, 1, 0}) - nail)));
        }
        CHECK(passes > 10);
        const double took = (last - first_pass) / (passes - 1) / 60;
        std::println("pendulum at {:.0f} km: {:.4f} s a swing, the formula says {:.4f}; {:.4f} mm from its nail at most; after a minute it still swings by {:.4f} of 0.2", from / 1000, took, period, off * 1000, widest);
        CHECK(widest > 0.19 && widest < 0.201 && std::abs(took - period) < 0.01 * period && off < 0.001);
    }
}

// A weight on a spring swings as often as it says and hangs as deep as it must; damped by 1 it does not swing.
void test_spring() {
    for (const float hertz : {0.5f, 2.0f, 5.0f}) {
        World world;
        const BodyId fixed = wall(world, {0, 5, 0}), weight = box(world, {0, 4, 0}, {0.2f, 0.2f, 0.2f});
        JointSetup s{.kind = JointKind::slider, .a = fixed, .b = weight, .at = {0, 4, 0}};
        s.spring = {.hertz = hertz};
        const JointId slider = world.connect(s);
        const double sag = kGravity / std::pow(2 * kPi * static_cast<double>(hertz), 2);
        double first = -1, last = 0;
        int passes = 0;
        double before = 1;
        for (int i = 1; i <= 60 * 10; ++i) {
            world.step(kStep);
            const double now = static_cast<double>(world.measure(slider)) + sag;
            if (before > 0 && now <= 0) {
                last = i - now / (now - before);
                first = first < 0 ? last : first, ++passes;
            }
            before = now;
        }
        const double often = (passes - 1) * 60 / (last - first);
        world.set_spring(slider, {.hertz = hertz, .damping = 1});
        double over = 0;
        for (int i = 0; i < 60 * 10; ++i) {
            world.step(kStep);
        }
        over = static_cast<double>(world.measure(slider)) + sag;
        std::println("spring of {} Hz: swings {:.3f} times a second, and damped it hangs {:.4f} m lower, the formula says {:.4f}", hertz, often, sag - over, sag);
        CHECK(std::abs(often - static_cast<double>(hertz)) < 0.02 * static_cast<double>(hertz) && std::abs(over) < 0.01 * sag + 0.0001);
    }
}

// A motor speeds a wheel up by strength / inertia until it has its speed, and counts beyond a full turn. As a brake it holds what it can hold.
void test_motor() {
    World world({.gravity = {}});
    const BodyId fixed = wall(world, {0, 5, 0}), wheel = box(world, {0, 4, 0}, {0.5f, 0.5f, 0.1f});
    JointSetup s{.kind = JointKind::hinge, .a = fixed, .b = wheel, .at = {0, 4, 0}};
    s.axis = {0, 0, 1};
    const double mass = static_cast<double>(world.mass(wheel)), about = mass * 0.5 / 3;
    s.motor = {.speed = 10, .strength = static_cast<float>(about * 4)};  // 4 radians a second more in each second
    const JointId hinge = world.connect(s);
    for (int i = 0; i < 60; ++i) {
        world.step(kStep);
    }
    const double after_one = static_cast<double>(world.spin(wheel).z);
    for (int i = 0; i < 60 * 9; ++i) {
        world.step(kStep);
    }
    const double formula = 10 * 10 - 10 * 10 / (2 * 4.0);  // less what it lacked while it sped up
    std::println("motor: {:.3f} rad/s after a second, the formula says 4; then {:.3f} of 10; turned by {:.2f}, the formula says {:.2f}", after_one, world.spin(wheel).z, world.measure(hinge), formula);
    CHECK(std::abs(after_one - 4) < 0.02 && std::abs(static_cast<double>(world.spin(wheel).z) - 10) < 0.01 && std::abs(static_cast<double>(world.measure(hinge)) - formula) < 0.1);

    World heavy;  // a lift: with too little strength it sinks
    for (const float share : {1.1f, 0.9f}) {
        const BodyId post = wall(heavy, {static_cast<double>(share) * 20, 5, 0}), load = box(heavy, {static_cast<double>(share) * 20, 3, 0}, {0.3f, 0.3f, 0.3f});
        JointSetup lift{.kind = JointKind::slider, .a = post, .b = load, .at = {static_cast<double>(share) * 20, 3, 0}};
        lift.motor = {.speed = 1, .strength = heavy.mass(load) * 9.81f * share};
        const JointId id = heavy.connect(lift);
        for (int i = 0; i < 120; ++i) {
            heavy.step(kStep);
        }
        std::println("lift with {} of the strength it needs: {:.3f} m in 2 s", share, heavy.measure(id));
        CHECK(share > 1 ? std::abs(heavy.measure(id) - 1.5f) < 0.05f : std::abs(heavy.measure(id) + 1.96f) < 0.05f);  // 0.98 m/s2: up to 1 m/s and on; or down
    }
}

// A door that is flung open stops where it must, both ways. A rope lets go of nothing beyond its length.
void test_limits() {
    World world({.gravity = {}});
    const BodyId post = wall(world, {0, 1, 0}), door = box(world, {0.6, 1, 0}, {0.5f, 1, 0.03f});
    JointSetup s{.kind = JointKind::hinge, .a = post, .b = door, .at = {0.1, 1, 0}};
    s.low = -0.5f, s.high = 1.5f;
    const JointId hinge = world.connect(s);
    float least = 0, most = 0;
    for (const float push : {-300.0f, 600.0f}) {
        world.push(door, {0, 0, push}, {0.5f, 0, 0});
        for (int i = 0; i < 120; ++i) {
            world.step(kStep);
            least = std::min(least, world.measure(hinge)), most = std::max(most, world.measure(hinge));
        }
    }
    std::println("a door between -0.5 and 1.5 went from {:.4f} to {:.4f}", least, most);
    CHECK(least > -0.52f && least < -0.48f && most > 1.48f && most < 1.52f);

    World air;
    const BodyId hook = wall(air, {0, 10, 0}), weight = box(air, {0, 9.5, 0}, {0.2f, 0.2f, 0.2f}, 2000);
    JointSetup rope{.kind = JointKind::rope, .a = hook, .b = weight, .at = {0, 10, 0}, .end = {0, 9.7, 0}};
    rope.high = 3;
    const JointId id = air.connect(rope);
    float longest = 0;
    int free = 0;
    for (int i = 0; i < 300; ++i) {
        air.step(kStep);
        longest = std::max(longest, air.measure(id));
        free += air.pull(id) == 0 ? 1 : 0;
    }
    const float carries = air.mass(weight) * 9.81f;
    std::println("a rope of 3 m, after a fall of 2.7 m: {:.4f} m at most, free for {} steps, now pulls with {:.1f} N of {:.1f}", longest, free, air.pull(id), carries);
    CHECK(longest < 3.01f && free > 40 && free < 50 && std::abs(air.pull(id) - carries) < 0.01f * carries);  // sqrt(2 * 2.7 / g) is 44.5 steps
}

// Thirty links, held out sideways, swing down like a whip. How far the weight at their end gets from the nail, at most and when it hangs.
struct Chain {
    float most = 0, hangs = 0, fastest = 0;
};
Chain swing_chain(float density, bool with_rope) {
    World world;
    const BodyId nail = wall(world, {0, 20, 0});
    BodyId last = nail;
    for (int i = 0; i < 30; ++i) {
        const BodyId link = box(world, {0.2 + i * 0.4, 20, 0}, {0.18f, 0.05f, 0.05f});
        world.connect({.kind = JointKind::ball, .a = last, .b = link, .at = {i * 0.4, 20, 0}});
        last = link;
    }
    const BodyId weight = box(world, {12.2, 20, 0}, {0.2f, 0.2f, 0.225f}, density);
    world.connect({.kind = JointKind::ball, .a = last, .b = weight, .at = {12, 20, 0}});
    if (with_rope) {
        JointSetup rope{.kind = JointKind::rope, .a = nail, .b = weight, .at = {0, 20, 0}, .end = {12, 20, 0}};
        rope.high = 12;
        world.connect(rope);
    }
    Chain out;
    for (int i = 0; i < 60 * 40; ++i) {
        world.step(kStep);
        if (i == 60 * 20) {
            world.push(weight, {0, 0, world.mass(weight) * 20});  // and a hard blow: it must not fly to pieces
        }
        const float reach = length(world.where(weight).at + turned(world.where(weight).turn, {-0.2f, 0, 0}) - Place{0, 20, 0}), fast = length(world.velocity(weight));
        CHECK(std::isfinite(reach) && std::isfinite(fast));
        out.most = std::max(out.most, reach), out.hangs = reach, out.fastest = std::max(out.fastest, fast);
    }
    return out;
}

// Chains under load; a short beam of welded boxes bends little (joint.hpp says why no long one); too weak a joint breaks, and only that one.
void test_load() {
    const Chain light = swing_chain(50, false), heavy = swing_chain(500, false), roped = swing_chain(500, true);
    std::println("a chain of 12 m with twice a link's weight at its end gets {:.3f} m long at most; with twenty times {:.3f}; and with a rope beside it {:.3f}", light.most, heavy.most, roped.most);
    std::println("fastest: {:.1f}, {:.1f} and {:.1f} m/s", light.fastest, heavy.fastest, roped.fastest);
    // The first two do stretch, and engine/README.md says so. The limits keep it from getting worse; who needs better adds the rope.
    CHECK(light.most < 12 * 1.03f && heavy.most < 12 * 1.09f && roped.most < 12 * 1.01f);
    CHECK(light.fastest < 40 && heavy.fastest < 40 && roped.fastest < 40);

    World beam;
    BodyId before = wall(beam, {0, 5, 0});
    for (int i = 0; i < 3; ++i) {
        const BodyId next = box(beam, {0.3 + i * 0.5, 5, 0}, {0.25f, 0.1f, 0.1f});
        beam.connect({.kind = JointKind::weld, .a = before, .b = next, .at = {0.05 + i * 0.5, 5, 0}});
        before = next;
    }
    for (int i = 0; i < 300; ++i) {
        beam.step(kStep);
    }
    std::println("a beam of three, 1.5 m long: its end hangs {:.4f} m lower; {} awake", 5 - beam.where(before).at.y, beam.awake());
    CHECK(beam.where(before).at.y > 4.98 && beam.awake() == 0);

    World weak;
    const BodyId hook = wall(weak, {0, 5, 0}), one = box(weak, {0, 4, 0}, {0.2f, 0.2f, 0.2f}), two = box(weak, {0, 3, 0}, {0.2f, 0.2f, 0.2f});
    const float weighs = weak.mass(one) * 9.81f;
    const JointId strong = weak.connect({.a = hook, .b = one, .at = {0, 4.5, 0}, .breaks = 2.2f * weighs});
    const JointId thin = weak.connect({.a = one, .b = two, .at = {0, 3.5, 0}, .breaks = 0.9f * weighs});
    for (int i = 0; i < 60; ++i) {
        weak.step(kStep);
    }
    CHECK(weak.alive(strong) && !weak.alive(thin) && weak.where(two).at.y < 0 && weak.where(one).at.y > 3.99);
    CHECK(weak.remove(one) && !weak.alive(strong) && !weak.disconnect(strong));
}

// A pure twist, without any pull, on each kind of joint and in each way in which it holds: 9 tenths of what it bears it bears, 11 tenths break it. One
// without such a limit bears all, and a hinge breaks by nothing about the axis that it leaves free.
void test_twist_breaks() {
    constexpr float kBears = 50;  // newton metres
    struct Case {
        const char* name;
        JointSetup joint;
        Vec3 about;
        bool free = false;
    };
    const float one_sided = 0;  // a limit that is reached already, as the cone below is: what swings into one hits it harder than it pushes
    const std::vector<Case> cases{
        {"weld", {.kind = JointKind::weld}, {0.6f, 0, 0.8f}},
        {"slider", {.kind = JointKind::slider}, {0, 1, 0}},
        {"hinge, across its axis", {.kind = JointKind::hinge}, {1, 0, 0}},
        {"hinge, against its limit", {.kind = JointKind::hinge, .high = one_sided}, {0, 1, 0}},
        {"hinge, against its brake", {.kind = JointKind::hinge, .motor = {.speed = 0, .strength = 1000}}, {0, 1, 0}},
        {"hinge, free", {.kind = JointKind::hinge}, {0, 1, 0}, true},
        {"ball, against its limit", {.kind = JointKind::ball, .high = one_sided}, {0, 1, 0}},
        {"ball, against its cone", {.kind = JointKind::ball, .lean = 0}, {1, 0, 0}},
        {"ball, against its brake", {.kind = JointKind::ball, .motor = {.speed = 0, .strength = 1000}}, {1, 0, 0}},
    };
    for (const Case& c : cases) {
        for (const float share : {0.9f, 1.1f}) {
            for (const bool limited : {true, false}) {
                World world({.gravity = {}});
                const BodyId fixed = wall(world, {0, 0, 0}), held = box(world, {0, 0.5, 0}, {0.2f, 0.2f, 0.2f});
                JointSetup s = c.joint;
                s.a = fixed, s.b = held, s.at = {0, 0.2, 0};
                s.breaks_turning = limited ? kBears : s.breaks_turning;
                const JointId joint = world.connect(s);
                float turning = 0;
                for (int i = 0; i < 120 && world.alive(joint); ++i) {
                    world.carry(held, {}, c.about * (kBears * share * std::min(1.0f, static_cast<float>(i) / 60)));  // slowly more, so that nothing swings
                    world.step(kStep);
                    turning = world.alive(joint) ? world.turning(joint) : turning;
                }
                const bool holds = world.alive(joint), should = c.free || !limited || share < 1;
                if (limited) {
                    std::println("{}: twisted with {:.0f} Nm of {:.0f} it {}, and last passed on {:.1f}", c.name, kBears * share, kBears, holds ? "holds" : "breaks", turning);
                }
                CHECK(holds == should);
                CHECK(!holds || std::abs(turning - (c.free ? 0 : kBears * share)) < 0.02f * kBears);
            }
        }
    }
}

// Two and three that hang on each other whirl through empty space, and nobody gives them anything: however they turn, they have no more energy than at first.
// A hinge and a slider once drove themselves, and a ball joint whose bone leaned straight backwards.
void test_whirling_keeps_energy() {
    const auto energy = [](const World& world, const std::vector<BodyId>& all) {
        double sum = 0;
        for (const BodyId id : all) {
            sum += static_cast<double>(world.mass(id) * dot(world.velocity(id), world.velocity(id)) + dot(world.angular_momentum(id), world.spin(id))) / 2;
        }
        return sum;
    };
    for (const JointKind kind : {JointKind::ball, JointKind::hinge, JointKind::slider, JointKind::weld}) {
        double most = 0;
        for (int run = 0; run < 40; ++run) {
            Dice dice{static_cast<std::uint32_t>(run) * 77 + 1};
            const auto any = [&](float up_to) { return (static_cast<float>(dice.next(2001)) / 1000 - 1) * up_to; };
            World world({.gravity = {}});
            std::vector<BodyId> all;
            const float apart = 0.5f + static_cast<float>(run % 4) * 0.5f;
            for (int i = 0; i < 2 + run % 2; ++i) {
                Setup s;
                s.solid.half = {0.2f, 0.3f, 0.25f}, s.where.at = {i * static_cast<double>(apart), 0, 0};
                s.velocity = {any(3), any(3), any(3)}, s.spin = {any(5), any(5), any(5)};
                all.push_back(world.add(s));
                if (i > 0) {
                    JointSetup joint{.kind = kind, .a = all[all.size() - 2], .b = all.back(), .at = {(i - 0.5) * static_cast<double>(apart), 0, 0}, .axis = {any(1), 1, any(1)}};
                    if (kind == JointKind::ball) {
                        joint.axis = {1, 0, 0}, joint.low = -0.3f, joint.high = 0.2f;
                    }
                    world.connect(joint);
                }
            }
            const double first = energy(world, all);
            for (int i = 0; i < 600; ++i) {
                world.step(kStep);
                most = std::max(most, energy(world, all) / first);
            }
        }
        std::println("{} whirling in empty space: {:.3f} times the energy of the beginning at most", kind == JointKind::ball ? "balls" : kind == JointKind::hinge ? "hinges" : kind == JointKind::slider ? "sliders" : "welds", most);
        CHECK(most < 1.02);
    }
}

// A blow counts by what the joint had to pass on, and not by where in a step it falls or how long the steps are. A ball strikes an arm on a wall from eight
// distances, so that it meets it in each eighth of a step. The force under which the joint just does not break is found by halving.
void test_blows() {
    constexpr float kNever = std::numeric_limits<float>::infinity();
    const auto holds = [](int beat, int eighth, float breaks, float breaks_turning) {
        World world({.gravity = {}});
        const BodyId fixed = wall(world, {0, 0, 0}), arm = box(world, {0.8, 0, 0}, {0.4f, 0.05f, 0.05f}, 2000);
        const JointId joint = world.connect({.kind = JointKind::weld, .a = fixed, .b = arm, .at = {0.4, 0, 0}, .breaks = breaks, .breaks_turning = breaks_turning});
        Setup s;
        s.solid = {.shape = Shape::ball, .half = {0.05f, 0, 0}}, s.density = 1000, s.velocity = {0, -12, 0};
        s.where.at = {0.8, 0.5 + eighth * 12.0 / beat / 8, 0};
        world.add(s);
        for (int i = 0; i < beat * 3 / 10 && world.alive(joint); ++i) {
            world.step(1.0f / static_cast<float>(beat));
        }
        return world.alive(joint);
    };
    for (const bool turns : {false, true}) {
        float least = 1e9f, most = 0;
        for (const int beat : {60, 120, 240}) {
            float here = 1e9f, at_most = 0;
            for (int eighth = 0; eighth < (kWatched ? 3 : 8); ++eighth) {
                float low = 1, high = 1e4f;
                while (high / low > 1.02f) {
                    const float middle = std::sqrt(low * high);
                    (holds(beat, eighth, turns ? kNever : middle, turns ? middle : kNever) ? high : low) = middle;
                }
                here = std::min(here, high), at_most = std::max(at_most, high);
            }
            std::println("the same blow in each eighth of a step, {} steps a second: the joint has to bear {:.0f} to {:.0f} {}", beat, here, at_most, turns ? "Nm" : "N");
            least = std::min(least, here), most = std::max(most, at_most);
        }
        CHECK(most < 1.5f * least);
    }
}

// 200 chains and doors among each other on a floor: the same on any number of threads, and in the end asleep.
void test_threads() {
    std::vector<Place> first;
    for (const unsigned threads : {1U, 16U}) {
        Jobs jobs(threads);
        World world;
        box(world, {0, -0.5, 0}, {40, 0.5f, 40}, 0);
        std::vector<BodyId> all;
        for (int i = 0; i < 40; ++i) {
            BodyId last;
            for (int k = 0; k < 6; ++k) {
                const Place at{(i % 8) * 1.1 - 4, 1.0 + (i / 8) * 0.9, k * 0.62 - 2 + (i % 3) * 0.2};
                const BodyId link = box(world, at, {0.15f, 0.15f, 0.28f});
                if (k > 0) {
                    JointSetup s{.kind = i % 2 == 0 ? JointKind::ball : JointKind::hinge, .a = last, .b = link, .at = at + Vec3{0, 0, -0.31f}};
                    s.axis = {1, 0, 0};
                    world.connect(s);
                }
                last = link;
                all.push_back(link);
            }
        }
        for (int i = 0; i < 60 * 15; ++i) {
            world.step(kStep, &jobs);
        }
        std::vector<Place> places;
        for (const BodyId id : all) {
            places.push_back(world.where(id).at);
        }
        std::println("40 chains in a heap on {} threads: {} of 240 awake after 15 s", threads, world.awake());
        first = first.empty() ? places : first;
        CHECK(first == places && world.awake() == 0);
        CHECK(std::ranges::all_of(places, [](Place p) { return p.y > 0.1; }));
    }
}

void test_refused() {
    World world;
    const BodyId a = wall(world, {}), b = wall(world, {1, 0, 0}), c = box(world, {2, 0, 0}, {0.1f, 0.1f, 0.1f});
    const auto refused = [&](const JointSetup& s) {
        try {
            world.connect(s);
        } catch (const std::invalid_argument&) {
            return true;
        }
        return false;
    };
    CHECK(refused({.a = a, .b = b}) && refused({.a = c, .b = c}) && refused({.a = a, .b = {}}));
    CHECK(refused({.a = a, .b = c, .axis = {}}) && refused({.a = a, .b = c, .low = 1, .high = 0}) && !refused({.a = a, .b = c}));
}

}  // namespace

int main() {
    test_pendulum();
    test_spring();
    test_motor();
    test_limits();
    test_load();
    test_twist_breaks();
    test_whirling_keeps_energy();
    test_blows();
    test_threads();
    test_refused();
}

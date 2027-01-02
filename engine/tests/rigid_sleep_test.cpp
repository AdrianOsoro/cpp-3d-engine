// Sleep saves work and takes no motion away: whoever still has somewhere to go goes there, however slowly. What lies still on something sleeps as before.
#include <algorithm>
#include <cmath>
#include <print>

#include "engine/rigid/world/world.hpp"
#include "engine/tests/check.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60;

void run(World& world, double seconds) {
    for (int i = 0, n = static_cast<int>(std::lround(seconds * 60)); i < n; ++i) {
        world.step(kStep);
    }
}
Setup crate(Place at, float half = 0.5f) { return {.solid = {.half = {half, half, half}}, .where = {at, {}}}; }
Setup floor() { return {.solid = {.half = {50, 0.5f, 50}}, .where = {{0, -0.5, 0}, {}}, .density = 0}; }

// Without gravity a crate drifts by a millimetre a second, for ten minutes, and turns by a thousandth of a radian in each.
void test_drifts() {
    World world({.gravity = {}});
    Setup s = crate({});
    s.velocity = {0.001f, 0, 0}, s.spin = {0, 0.001f, 0};
    const BodyId id = world.add(s), rests = world.add(crate({0, 5, 0}));
    run(world, 600);
    const double went = world.where(id).at.x, turned = 2 * std::asin(static_cast<double>(world.where(id).turn.y));
    std::println("drifting at 1 mm/s for ten minutes: {:.4f} m and {:.4f} radians of 0.6", went, turned);
    CHECK(!world.asleep(id) && std::abs(went - 0.6) < 0.001 && std::abs(turned - 0.6) < 0.001 && world.asleep(rests));
}

// At the top of its flight a ball is slow. On the moon it is so for longer than half a second, and that is the time in which others fall asleep.
void test_top_of_flight() {
    for (const float gravity : {9.81f, 1.62f, 0.05f}) {
        World world({.gravity = {0, -gravity, 0}});
        world.add(floor());
        const float up = std::sqrt(2 * gravity * 2);
        const BodyId id = world.add({.solid = {.shape = Shape::ball, .half = {0.1f, 0, 0}}, .where = {{0, 1, 0}, {}}, .velocity = {0, up, 0}});
        double highest = 0;
        run(world, static_cast<double>(up / gravity));
        highest = world.where(id).at.y;
        run(world, static_cast<double>(up / gravity));
        std::println("with {} m/s2 a ball came {:.3f} m up, and was at {:.3f} m after as long again", gravity, highest - 1, world.where(id).at.y);
        CHECK(std::abs(highest - 3) < 0.05 && std::abs(world.where(id).at.y - 1) < 0.1);
    }
}

// A gate that a motor opens in ten minutes; and one that a stiff damper lets close as slowly.
void test_slow_motor() {
    World world;
    world.add(floor());
    const BodyId post = world.add({.solid = {.half = {0.1f, 1, 0.1f}}, .where = {{0, 1.5, 0}, {}}, .density = 0});
    const BodyId gate = world.add({.solid = {.half = {0.5f, 0.5f, 0.05f}}, .where = {{0.7, 1.5, 0}, {}}});
    const JointId hinge = world.connect({.kind = JointKind::hinge, .a = post, .b = gate, .at = {0.15, 1.5, 0}, .axis = {0, 1, 0}, .high = 1, .motor = {.speed = 0.002f, .strength = 500}});
    run(world, 300);
    std::println("a gate that goes 0.002 radians a second is at {:.4f} after five minutes", world.measure(hinge));
    CHECK(std::abs(world.measure(hinge) - 0.6f) < 0.01f && !world.asleep(gate));
    run(world, 300);
    CHECK(world.measure(hinge) > 0.99f && world.asleep(gate));  // it is open, and the motor only presses on
}

// It hangs on its joint alone and swings by 2 cm to each side, at 3 cm/s at most: that is slow, but no rest.
void test_small_swing() {
    World world;
    const BodyId nail = world.add({.solid = {.half = {0.05f, 0.05f, 0.05f}}, .where = {{0, 5, 0}, {}}, .density = 0});
    const double angle = 0.01;
    const BodyId bob = world.add({.solid = {.shape = Shape::ball, .half = {0.2f, 0, 0}}, .where = {{2 * std::sin(angle), 5 - 2 * std::cos(angle), 0}, {}}});
    world.connect({.a = nail, .b = bob, .at = {0, 5, 0}});
    run(world, 30);
    double widest = 0;
    for (int i = 0; i < 180; ++i) {
        world.step(kStep);
        widest = std::max(widest, std::abs(world.where(bob).at.x));
    }
    std::println("a pendulum that swung by 20 mm swings by {:.1f} mm after half a minute", widest * 1000);
    CHECK(widest > 0.014 && !world.asleep(bob));
}

// A wheel turns on an axle in a frame that stands on the floor. A ball turns as much as a box does, if something hangs on it.
void test_wheel() {
    for (const Shape shape : {Shape::ball, Shape::box}) {
        for (const bool stands : {false, true}) {
            World world;
            world.add(floor());
            Setup frame = crate({0, 0.5, 0});
            frame.density = stands ? 0 : 500;
            const BodyId below = world.add(frame);
            const BodyId wheel = world.add({.solid = {.shape = shape, .half = {0.2f, 0.2f, 0.2f}}, .where = {{0, 1.3, 0}, {}}, .spin = {0, 5, 0}});
            world.connect({.kind = JointKind::hinge, .a = below, .b = wheel, .at = {0, 1.3, 0}, .axis = {0, 1, 0}});
            run(world, 10);
            std::println("a wheel like a {} turns at {:.3f} of 5 radians a second after ten seconds", shape == Shape::ball ? "ball" : "box", world.spin(wheel).y);
            CHECK(!world.asleep(wheel) && world.spin(wheel).y > 4.9f);
        }
    }
}

// What only leans on a wall is not held by it: a boat at a jetty bobs on, and a ball that brushes a wall at the top of its flight comes down again.
void test_wall_holds_nobody() {
    for (const bool boat : {true, false}) {
        World world({.gravity = {0, boat ? -9.81f : -0.05f, 0}});
        world.add({.solid = {.half = {0.5f, 20, 5}}, .where = {{-0.5, 0, 0}, {}}, .density = 0, .friction = 0});
        Setup s = crate({0.5, 0, 0});
        s.velocity = {0, boat ? 0.05f : 0.3f, 0};
        const BodyId id = world.add(s);
        double low = 1, high = -1;
        for (int i = 0; i < 60 * 30; ++i) {  // pressed against the wall with a tenth of a newton for each kilo, and the boat bobs once in 6.3 s
            const float up = boat ? 9.81f - static_cast<float>(world.where(id).at.y) : 0;
            world.carry_awake(id, Vec3{-0.1f, up, 0} * world.mass(id), {});
            world.step(kStep);
            low = i > 60 * 23 ? std::min(low, world.where(id).at.y) : low, high = i > 60 * 23 ? std::max(high, world.where(id).at.y) : high;
        }
        std::println("{} at a wall: asleep {}, in the last seconds from {:.3f} to {:.3f} m", boat ? "a boat" : "a thing thrown up", world.asleep(id), low, high);
        CHECK(!world.asleep(id) && (boat ? low < -0.035 && high > 0.035 : std::abs(world.where(id).at.y - (0.3 * 30 - 0.025 * 900)) < 0.1));
    }
}

// One centimetre to each side on a rope of ten metres: at either end it is slower than 5 mm a second for a whole second. And a rod with a brake far too weak to
// hold it swings until it hangs straight, and sleeps there.
void test_slow_swings() {
    World world;
    const BodyId nail = world.add({.solid = {.half = {0.05f, 0.05f, 0.05f}}, .where = {{0, 15, 0}, {}}, .density = 0});
    const double angle = 0.001;
    const BodyId bob = world.add({.solid = {.shape = Shape::ball, .half = {0.2f, 0, 0}}, .where = {{10 * std::sin(angle), 15 - 10 * std::cos(angle), 0}, {}}});
    world.connect({.a = nail, .b = bob, .at = {0, 15, 0}});
    double widest = 0;
    for (int i = 0; i < 60 * 30; ++i) {
        world.step(kStep);
        widest = i > 60 * 23 ? std::max(widest, std::abs(world.where(bob).at.x)) : widest;
    }
    std::println("on ten metres of rope 10 mm are {:.1f} mm after half a minute, asleep: {}", widest * 1000, world.asleep(bob));
    CHECK(!world.asleep(bob) && widest > 0.007);

    for (const float strength : {0.005f, 20.0f}) {
        World other;
        const BodyId post = other.add({.solid = {.half = {0.05f, 0.05f, 0.05f}}, .where = {{0, 5, 0}, {}}, .density = 0});
        const Quat turn = turn_about({0, 0, 1}, 0.02f);
        const BodyId rod = other.add({.solid = {.half = {0.05f, 0.5f, 0.05f}}, .where = {Place{0, 5, 0} + turned(turn, {0, -0.5f, 0}), turn}});
        other.connect({.kind = JointKind::hinge, .a = post, .b = rod, .at = {0, 5, 0}, .axis = {0, 0, 1}, .motor = {.speed = 0, .strength = strength}});
        run(other, 90);
        const double leans = 2 * std::asin(static_cast<double>(other.where(rod).turn.z));
        std::println("a rod that leaned by 0.02 with a brake of {} N m leans by {:.5f}, asleep: {}", strength, leans, other.asleep(rod));
        CHECK(other.asleep(rod) && (strength < 1 ? std::abs(leans) < 0.0003 : std::abs(leans - 0.02) < 0.001));
    }
}

// A gate against a stone: its motor presses for ever and nothing moves.
void test_blocked_motor() {
    World world;
    world.add(floor());
    const BodyId post = world.add({.solid = {.half = {0.1f, 1, 0.1f}}, .where = {{0, 1.5, 0}, {}}, .density = 0});
    const BodyId gate = world.add({.solid = {.half = {0.5f, 0.5f, 0.05f}}, .where = {{0.7, 1.5, 0}, {}}});
    world.add({.solid = {.half = {0.1f, 0.1f, 0.1f}}, .where = {{1, 1.5, -0.3}, {}}, .density = 0});
    world.connect({.kind = JointKind::hinge, .a = post, .b = gate, .at = {0.15, 1.5, 0}, .axis = {0, 1, 0}, .motor = {.speed = 0.5f, .strength = 50}});
    run(world, 10);
    std::println("a gate whose motor presses it on a stone is asleep: {}", world.asleep(gate));
    CHECK(world.asleep(gate));
}

// A slope so gentle, or so rough, that hardly anything is left to pull: what starts from rest has gone a t^2 / 2 all the same.
void test_slow_starts() {
    for (const float rough : {0.0f, 0.3f}) {
        for (const float pull : {0.02f, 0.05f, 0.08f, 0.3f}) {
            World world({.gravity = {rough * 9.81f + pull, -9.81f, 0}});
            Setup ground = floor();
            ground.friction = rough;
            world.add(ground);
            Setup s = crate({0, 0.5, 0});
            s.friction = rough;
            const BodyId id = world.add(s);
            run(world, 10);
            const double went = world.where(id).at.x, should = 50 * static_cast<double>(pull);
            std::println("friction {}: pulled with {} m/s2 it went {:.3f} m of {:.3f} in ten seconds", rough, pull, went, should);
            CHECK(!world.asleep(id) && std::abs(went - should) < 0.05 * should);
        }
    }
}

// A crate that is set down a centimetre beside one that sleeps falls asleep as well, and wakes nobody.
void test_beside_a_sleeper() {
    World world;
    world.add(floor());
    const BodyId first = world.add(crate({0, 0.5, 0}));
    run(world, 3);
    CHECK(world.asleep(first));
    const BodyId second = world.add(crate({1.01, 0.5, 0}));
    run(world, 3);
    CHECK(world.asleep(first) && world.asleep(second));
}

// A crate on a floor, one on top of it, one that hangs at rest, and one that is held by a force as by water: they all sleep. Who does not wish to does not.
void test_at_rest() {
    World world;
    world.add(floor());
    const BodyId low = world.add(crate({0, 0.5, 0})), high = world.add(crate({0, 1.5, 0})), hangs = world.add(crate({5, 3, 0})), swims = world.add(crate({10, 3, 0}));
    const BodyId nail = world.add({.solid = {.half = {0.05f, 0.05f, 0.05f}}, .where = {{5, 5, 0}, {}}, .density = 0});
    world.connect({.a = nail, .b = hangs, .at = {5, 5, 0}});
    Setup restless = crate({-5, 0.5, 0});
    restless.sleeps = false;
    const BodyId other = world.add(restless);
    for (int i = 0; i < 120; ++i) {
        world.carry(swims, {0, 9.81f * world.mass(swims), 0}, {});
        world.step(kStep);
    }
    CHECK(world.asleep(low) && world.asleep(high) && world.asleep(hangs) && world.asleep(swims) && !world.asleep(other));

    World awake({.sleep = false});
    awake.add(floor());
    const BodyId id = awake.add(crate({0, 0.5, 0}));
    run(awake, 3);
    CHECK(!awake.asleep(id));
}

}  // namespace

int main() {
    test_drifts();
    test_top_of_flight();
    test_slow_motor();
    test_small_swing();
    test_wheel();
    test_wall_holds_nobody();
    test_slow_swings();
    test_blocked_motor();
    test_slow_starts();
    test_beside_a_sleeper();
    test_at_rest();
    std::println("nothing that moves is put to sleep: all good");
}

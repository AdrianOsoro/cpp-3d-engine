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
    test_at_rest();
    std::println("nothing that moves is put to sleep: all good");
}

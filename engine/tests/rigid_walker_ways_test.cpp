// What else legs can do where there are no cells: crouch, climb ladders, swim, and stand on lifts and turntables.
#include <algorithm>
#include <array>
#include <cmath>
#include <print>

#include "engine/rigid/effects/pool.hpp"
#include "engine/rigid/people/walker.hpp"
#include "engine/tests/check.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60;

BodyId block(World& world, Vec3 low, Vec3 high) {
    Setup s;
    s.solid.half = (high - low) * 0.5f, s.where.at = Place{} + (low + high) * 0.5f, s.density = 0;
    return world.add(s);
}
World with_floor() {
    World world;
    block(world, {-50, -1, -50}, {50, 0, 50});
    return world;
}

// Under a low roof it gets only crouching, does not stand up there, and does so by itself behind it. Its feet stay on the ground all the time.
void test_crouch() {
    World world = with_floor();
    block(world, {2, 1.3f, -2}, {4, 3, 2});
    Walker upright({0, 0.01, 0}), low({0, 0.01, 0});
    float lowest = 9;
    for (int i = 0; i < 240; ++i) {
        upright.step(world, {.velocity = {2, 0, 0}}, kStep);
        const bool wants = low.feet().x > 1 && low.feet().x < 2.5;  // lets go of the key in the middle
        low.step(world, {.velocity = {2, 0, 0}, .crouch = wants}, kStep);
        CHECK(low.on_ground() && std::abs(low.feet().y) < 0.012);
        lowest = std::min(lowest, low.height());
        if (low.feet().x > 1.9 && low.feet().x < 4.1) {
            CHECK(low.height() < 1.2f);
        }
    }
    CHECK(upright.feet().x < 1.71 && low.feet().x > 7 && lowest == 1.1f && low.height() == 1.8f);
    // Under a floor that comes down to its head it stays as it is, and it can crouch in the air.
    Walker jumps({10, 0.01, 0});
    for (int i = 0; i < 90; ++i) {
        jumps.step(world, {.jump = i == 2 ? 1.0f : 0.0f, .crouch = i > 10 && i < 60}, kStep);
    }
    CHECK(jumps.on_ground() && jumps.height() == 1.8f && std::abs(jumps.feet().y) < 0.012);
}

// Up a tower by walking against its ladder, over the edge without a hop, and down again the same way.
void test_ladder() {
    World world = with_floor();
    block(world, {-1, 0, -3}, {1, 5, -1});
    const std::array<Ladder, 1> ladders{{{.foot = {0, 0, -1}, .height = 5}}};
    const Nearby nearby{.ladders = ladders};
    Walker w({0.1, 0.01, 1});
    float highest = 0, fastest = 0;
    Place before = w.feet();
    int steps = 0;
    const auto go = [&](const WalkerWish& wish) {
        w.step(world, wish, kStep, nearby);
        const Vec3 went = w.feet() - before;
        fastest = std::max(fastest, std::abs(went.y) / kStep);
        highest = std::max(highest, static_cast<float>(w.feet().y));
        before = w.feet();
        ++steps;
    };
    while (w.feet().z > -2) {
        go({.velocity = {0, 0, -2}});
        CHECK(steps < 60 * 8);
    }
    std::println("up a ladder of 5 m in {:.1f} s, at most {:.3f} m high and {:.2f} m/s up or down", static_cast<float>(steps) * kStep, highest, fastest);
    CHECK(w.on_ground() && !w.climbs() && std::abs(w.feet().y - 5) < 0.012 && highest < 5.08f && fastest < 1.8f);
    // Back to the edge and down. It is told to go down when it stands at the edge.
    fastest = 0;
    while (w.feet().z < -1.2) {
        go({.velocity = {0, 0, 1}});
    }
    CHECK(w.on_ground());
    for (int i = 0; i < 60 * 5; ++i) {
        go({.up = w.feet().y > 0.02 ? -1.0f : 0.0f});
    }
    std::println("down again to {:.3f} m, at most {:.2f} m/s", w.feet().y, fastest);
    CHECK(w.on_ground() && std::abs(w.feet().y) < 0.012 && fastest < 1.8f && w.feet().z > -0.8);
    // Half way up it hangs still when nothing is asked of it, and lets go when it is pulled away.
    while (w.feet().y < 2.5) {
        go({.velocity = {0, 0, -2}});
    }
    for (int i = 0; i < 30; ++i) {
        go({});
    }
    const double hangs = w.feet().y;
    for (int i = 0; i < 300; ++i) {
        go({});
    }
    CHECK(w.climbs() && std::abs(w.feet().y - hangs) < 0.001);
    go({.velocity = {0, 0, -1}});
    go({.jump = 1});
    CHECK(!w.climbs());
    for (int i = 0; i < 120; ++i) {
        go({});
        CHECK(!w.climbs());  // it does not take hold again on its way
    }
    CHECK(w.on_ground() && w.feet().z > 0.2 && std::abs(w.feet().y) < 0.012);
    // Who falls past a ladder catches it, and who walks by does not.
    Walker falls({0, 4, -0.6}), passes({-3, 0.01, -0.6});
    for (int i = 0; i < 120; ++i) {
        falls.step(world, {}, kStep, nearby);
        passes.step(world, {.velocity = {3, 0, 0}}, kStep, nearby);
        CHECK(!passes.climbs());
    }
    CHECK(falls.climbs() && falls.feet().y > 3 && passes.feet().x > 2.5);
}

// It wades in slowly, swims where it is deep, floats with its eyes out, dives and comes up, and climbs out over the bank. A river carries it along.
void test_water() {
    World world;
    block(world, {-20, -1, -10}, {0, 0, 10});       // the shore, a beach of steps and a deep pool
    for (int i = 0; i < 10; ++i) {
        block(world, {static_cast<float>(i) * 0.6f, -4, -10}, {static_cast<float>(i + 1) * 0.6f, -0.2f * static_cast<float>(i + 1), 10});
    }
    block(world, {6, -5, -10}, {20, -4, 10});
    block(world, {20, -5, -10}, {30, 0, 10});       // a bank, 20 cm above the water
    const PoolSetup lake{.low = {0, -5, -10}, .high = {20, -0.2, 10}};
    const Nearby nearby{.water = &lake};
    Walker w({-2, 0.01, 0});
    int steps = 0;
    double knee = 0;
    float highest = 0;
    while (w.feet().x < 22 && ++steps < 60 * 60) {
        const Place before = w.feet();
        w.step(world, {.velocity = {2, 0, 0}}, kStep, nearby);
        if (before.x < 3 && w.feet().x >= 3) {
            knee = (w.feet().x - before.x) / static_cast<double>(kStep);
        }
        highest = std::max(highest, static_cast<float>(w.feet().y));
        CHECK(w.feet().x < 8 || w.feet().x > 19 || (w.swims() && w.feet().y < -1.6 && w.feet().y > -2.0));
    }
    std::println("across the lake and out in {:.1f} s; at 3 m it waded with {:.2f} m/s", static_cast<float>(steps) * kStep, knee);
    CHECK(w.on_ground() && !w.swims() && std::abs(w.feet().y) < 0.012 && highest < 0.4f && knee < 1.8 && knee > 1.2);

    Walker still({12, -1.5, 0}), dives({14, -1.5, 3}), drops({16, 6, -3});
    double deepest = 0;
    for (int i = 0; i < 60 * 12; ++i) {
        still.step(world, {}, kStep, nearby);
        dives.step(world, {.up = i < 300 ? -1.0f : 1.0f}, kStep, nearby);
        drops.step(world, {}, kStep, nearby);
        deepest = std::min(deepest, drops.feet().y);
        if (i == 299) {
            CHECK(dives.feet().y < -3.9);  // on the bottom
        }
    }
    const double floats = -0.2 - 1.8 * 0.88;
    std::println("it floats {:.3f} m deep, {:.3f} as it should; from 6 m up it went down to {:.2f}", still.feet().y, floats, deepest);
    CHECK(still.swims() && std::abs(still.feet().y - floats) < 0.02 && std::abs(dives.feet().y - floats) < 0.05 && std::abs(drops.feet().y - floats) < 0.05);
    CHECK(dot(still.velocity(), still.velocity()) < 1e-4f && deepest < -2.2 && std::abs(still.feet().x - 12) < 0.01);

    const PoolSetup river{.low = {0, -5, -10}, .high = {20, -0.2, 10}, .flow = {0, 0, 1}};
    Walker drifts({12, -1.8, -8}), against({14, -1.8, 0});
    for (int i = 0; i < 60 * 6; ++i) {
        drifts.step(world, {}, kStep, {.water = &river});
        against.step(world, {.velocity = {0, 0, -5}}, kStep, {.water = &river});
    }
    CHECK(std::abs(drifts.velocity().z - 1) < 0.01f && drifts.feet().z > -2.6 && std::abs(against.velocity().z + 0.2f) < 0.01f);  // no faster than it can swim
}

// Out of a pool whose rim sticks out over the water, but not up a wall that is too high.
void test_rim() {
    for (const float lip : {0.0f, 0.02f, 0.1f}) {
        World world;
        block(world, {-10, -5, -10}, {0, -4, 10});
        block(world, {0, -5, -10}, {10, 0, 10});
        block(world, {-lip, -0.1f, -10}, {0.5f, 0.03f, 10});
        const PoolSetup pool{.low = {-10, -4, -10}, .high = {0, -0.15, 10}}, low_pool{.low = {-10, -4, -10}, .high = {0, -1.5, 10}};
        Walker out({-3, -1.7, 0}), stays({-3, -3, 3});
        for (int i = 0; i < 60 * 8; ++i) {
            out.step(world, {.velocity = {1.9f, 0, 0}}, kStep, {.water = &pool});
            stays.step(world, {.velocity = {1.9f, 0, 0}}, kStep, {.water = &low_pool});
        }
        std::println("with a rim of {:.2f} m it is at x = {:.2f}, {:.2f} m high", lip, out.feet().x, out.feet().y);
        CHECK(out.on_ground() && out.feet().x > 1 && stays.swims() && stays.feet().y < -2.5);
    }
}

// A lift goes up and down with it, a turntable round and round: it stays where it stood, on the ground all the time.
void test_platforms() {
    World world = with_floor();
    const BodyId post = block(world, {-3, 0, 3}, {-2.8f, 1, 3.2f}), hub = block(world, {9.9f, 0, -0.1f}, {10.1f, 0.1f, 0.1f});
    Setup lift;
    lift.solid.half = {1, 0.1f, 1}, lift.where.at = {0, 0.4, 0};
    const BodyId floor = world.add(lift);
    const JointId drive = world.connect({.kind = JointKind::slider, .a = post, .b = floor, .at = {0, 0.4, 0}, .axis = {0, 1, 0}, .motor = {.speed = 1.5f, .strength = 20'000}});
    Setup table;
    table.solid.half = {3, 0.1f, 3}, table.where.at = {10, 0.3, 0};
    const BodyId round = world.add(table);
    world.connect({.kind = JointKind::hinge, .a = hub, .b = round, .at = {10, 0.3, 0}, .axis = {0, 1, 0}, .motor = {.speed = 1, .strength = 50'000}});
    Walker rides({0.3, 0.52, 0.2}), turns({12, 0.42, 0});
    float off = 0, wide = 0, high = 0;
    for (int i = 0; i < 60 * 12; ++i) {
        if (i % 240 == 120) {
            world.set_motor(drive, {.speed = -1.5f, .strength = 20'000});
        } else if (i % 240 == 0) {
            world.set_motor(drive, {.speed = 1.5f, .strength = 20'000});
        }
        rides.step(world, {}, kStep);
        turns.step(world, {}, kStep);
        world.step(kStep);
        if (i > 10) {
            CHECK(rides.on_ground() && turns.on_ground());
            off = std::max(off, std::abs(static_cast<float>(rides.feet().y - world.where(floor).at.y) - 0.1f));
            wide = std::max(wide, std::abs(static_cast<float>(std::hypot(turns.feet().x - 10, turns.feet().z)) - 2));
            high = std::max(high, static_cast<float>(rides.feet().y));
        }
    }
    std::println("on a lift that went up to {:.2f} m its feet were off by {:.3f} m at most; on a turntable it slid {:.3f} m outwards in {:.1f} turns", high, off, wide, 12 / (2 * 3.14159f));
    CHECK(high > 3 && off < 0.05f && wide < 0.12f && std::abs(rides.feet().x - 0.3) < 0.02);
}

// Who steps off a sledge that glides goes on for a little, and who jumps on it comes down where they left it.
void test_step_off() {
    World world = with_floor();
    Setup sledge;
    sledge.solid.half = {2, 0.1f, 1}, sledge.where.at = {-20, 0.1, 0}, sledge.velocity = {4, 0, 0}, sledge.friction = 0;
    const BodyId under = world.add(sledge);
    Walker leaves({-20, 0.21, 0.6}), jumps({-19, 0.21, 0});
    double left_at = 0, stood = 0;
    for (int i = 0; i < 240; ++i) {
        const bool before = leaves.feet().y > 0.1;
        leaves.step(world, {.velocity = {0, 0, i > 60 && before ? 2.0f : 0.0f}}, kStep);
        stood = i == 60 ? jumps.feet().x - world.where(under).at.x : stood;  // it began at rest, and slipped until it went along
        jumps.step(world, {.jump = i == 60 ? 0.5f : 0.0f}, kStep);
        if (before && leaves.feet().y < 0.1) {
            left_at = leaves.feet().x;
            CHECK(leaves.velocity().x > 3);
        }
        world.step(kStep);
    }
    const double on_it = jumps.feet().x - world.where(under).at.x, slid = leaves.feet().x - left_at;
    std::println("off the sledge it went on for {:.2f} m; after a jump on it it stands {:.3f} m from where it stood", slid, on_it - stood);
    CHECK(left_at != 0 && slid > 0.15 && slid < 1 && leaves.velocity().x < 0.01f);
    CHECK(jumps.on_ground() && std::abs(on_it - stood) < 0.01 && std::abs(jumps.velocity().x - 4) < 0.1f);
}

}  // namespace

int main() {
    test_crouch();
    test_ladder();
    test_water();
    test_rim();
    test_platforms();
    test_step_off();
}

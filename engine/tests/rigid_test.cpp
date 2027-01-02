// Rigid bodies against formulas from a physics book, and the checks that the owner named for step F.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <print>
#include <string_view>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/rigid/world/world.hpp"
#include "engine/tests/check.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60;

Setup crate(Place at, Vec3 half = {0.5f, 0.5f, 0.5f}) { return {.solid = {.half = half}, .where = {at, {}}}; }
Setup ground(Place middle = {}, Vec3 half = {50, 0.5f, 50}) {  // its top lies half.y above the middle
    Setup s = crate(middle, half);
    s.density = 0;
    return s;
}

// A body that nothing touches falls g t^2 / 2. Steps of equal length add g t dt / 2 at most.
void test_fall() {
    World world;
    const BodyId id = world.add(crate({10, 100, -5}));
    for (int i = 1; i <= 120; ++i) {
        world.step(kStep);
        const double t = i / 60.0, fallen = 100 - world.where(id).at.y;
        CHECK(fallen >= 9.81 * t * t / 2 - 1e-3 && fallen <= 9.81 * t * (t + 1.0 / 60) / 2 + 1e-3);
    }
    CHECK(std::abs(world.velocity(id).y + 19.62f) < 1e-3f && world.where(id).at.x == 10);
    std::println("fall: {:.3f} m in 2 s, the formula says 19.620", 100 - world.where(id).at.y);
}

// A plank thrown without weight tumbles, but keeps its angular momentum and its energy.
void test_spin() {
    World world({.gravity = {}});
    Setup s = crate({}, {1, 0.1f, 0.4f});
    s.spin = {0.3f, 0.2f, 6};
    s.where.turn = looking(0.4f, 0.3f);
    const BodyId id = world.add(s);
    const Vec3 first = world.angular_momentum(id);
    const float energy = dot(first, world.spin(id));
    float worst = 0, worst_energy = 0, most_wobble = 0;
    for (int i = 0; i < 60 * 60; ++i) {
        world.step(kStep);
        worst = std::max(worst, length(world.angular_momentum(id) - first) / length(first));
        worst_energy = std::max(worst_energy, std::abs(dot(world.angular_momentum(id), world.spin(id)) / energy - 1));
        most_wobble = std::max(most_wobble, length(world.spin(id) - s.spin));
    }
    std::println("spin: after a minute the momentum is off by {:.4f} %, the energy by {:.3f} % at most", static_cast<double>(worst * 100), static_cast<double>(worst_energy * 100));
    CHECK(worst < 5e-3f && worst_energy < 0.02f && most_wobble > 0.1f);
}

struct Stack {
    float sideways = 0, sunk = 0, leaned = 0;
    int asleep_after = -1;
};
Stack stack_of_ten(Place at) {
    World world;
    world.add(ground({at.x, at.y - 0.5, at.z}));
    std::vector<BodyId> boxes;
    for (int i = 0; i < 10; ++i) {
        boxes.push_back(world.add(crate({at.x, at.y + 0.5 + i, at.z})));
    }
    Stack result;
    for (int i = 1; i <= 60 * 60; ++i) {
        world.step(kStep);
        for (std::size_t k = 0; k < boxes.size(); ++k) {
            const Transform& w = world.where(boxes[k]);
            const Vec3 off = w.at - Place{at.x, at.y + 0.5 + static_cast<double>(k), at.z};
            result.sideways = std::max(result.sideways, length({off.x, 0, off.z}));
            result.sunk = std::max(result.sunk, std::abs(off.y));
            result.leaned = std::max(result.leaned, 1 - turned(w.turn, {0, 1, 0}).y);
        }
        if (result.asleep_after < 0 && world.awake() == 0) {
            result.asleep_after = i;
        }
    }
    CHECK(world.awake() == 0);
    return result;
}
void test_stack() {
    const Stack here = stack_of_ten({0, 0, 0}), far = stack_of_ten({300000.3, 0, -299999.7});
    std::println("ten boxes: {:.5f} m sideways and {:.4f} m down at most, asleep after {:.2f} s; 300 km out {:.5f} m, {:.4f} m, {:.2f} s", static_cast<double>(here.sideways),
                 static_cast<double>(here.sunk), here.asleep_after / 60.0, static_cast<double>(far.sideways), static_cast<double>(far.sunk), far.asleep_after / 60.0);
    for (const Stack& s : {here, far}) {
        CHECK(s.sideways < 1e-3f && s.sunk < 0.06f && s.leaned < 1e-4f && s.asleep_after > 0 && s.asleep_after < 60 * 3);
    }
}

// 20 m and more over a floor made of blocks: it stops where the formula says, and never hops at a seam.
void test_slide_over_blocks() {
    World world;
    for (int x = -2; x < 40; ++x) {
        for (int z = -2; z < 2; ++z) {
            Setup s = ground({x + 0.5, -0.5, z + 0.5}, {0.5f, 0.5f, 0.5f});
            s.friction = 0.3f;
            s.solid.covered = kEast | kWest | kNorth | kSouth | kDown;
            world.add(s);
        }
    }
    Setup s = crate({0, 0.4, 0.13}, {0.4f, 0.4f, 0.4f});
    s.friction = 0.3f;
    s.velocity = {12, 0, 0};
    const BodyId id = world.add(s);
    float high = 0, tipped = 0, up = 0;
    for (int i = 0; i < 60 * 8; ++i) {
        world.step(kStep);
        high = std::max(high, static_cast<float>(world.where(id).at.y) - 0.4f);
        up = std::max(up, world.velocity(id).y);
        tipped = std::max(tipped, 1 - turned(world.where(id).turn, {0, 1, 0}).y);
    }
    const double way = world.where(id).at.x, formula = 12.0 * 12 / (2 * 0.3 * 9.81);
    std::println("slide: {:.2f} m over blocks, the formula says {:.2f}; highest hop {:.4f} m, z {:.4f}", way, formula, static_cast<double>(high), world.where(id).at.z);
    CHECK(way > 20 && std::abs(way - formula) < 0.5 && high < 0.002f && up < 0.05f && tipped < 1e-4f && world.asleep(id));
}

// At 100 m/s a body goes 1.67 m a step, and the wall is one block thick: from the front, at a slant, turning, and as a small ball.
void test_fast() {
    int thrown = 0;
    for (const float side : {0.0f, 0.4f, 1.0f}) {
        for (const float half : {0.05f, 0.25f, 0.5f}) {
            for (const Shape shape : {Shape::box, Shape::ball}) {
                for (int start = 0; start < 7; ++start) {
                    World world;
                    world.add(ground({10, 0, 0}, {0.5f, 30, 30}));
                    Setup s = crate({5 + start * 0.23, 0, 0}, {half, half, half});
                    s.solid.shape = shape;
                    s.velocity = unit(Vec3{1, 0, side}) * 100;
                    s.spin = {3, 5, static_cast<float>(start)};
                    const BodyId id = world.add(s);
                    double most = 0;
                    for (int i = 0; i < 30; ++i) {
                        world.step(kStep);
                        most = std::max(most, world.where(id).at.x);
                    }
                    CHECK(most < 9.5 && world.where(id).at.x < 9.5);  // never even its middle inside the wall
                    ++thrown;
                }
            }
        }
    }
    std::println("fast: {} bodies at 100 m/s, none passed a wall one block thick", thrown);
}

// Two that fly at each other at 100 m/s each: the middle of neither may ever get into the other, not even between two steps.
void test_fast_pair() {
    int count = 0, through = 0;
    for (const float small : {0.05f, 0.1f, 0.25f, 0.5f}) {
        for (const float large : {0.1f, 0.25f, 0.5f}) {
            for (int shapes = 0; shapes < 4; ++shapes) {
                for (int start = 0; start < 9; ++start) {
                    World world({.gravity = {}});
                    Setup a = crate({-9 + start * 0.37, 0.03 * start * static_cast<double>(large), 0}, {small, small, small}), b = crate({9, 0, 0}, {large, large, large});
                    a.solid.shape = shapes % 2 == 0 ? Shape::box : Shape::ball, b.solid.shape = shapes < 2 ? Shape::box : Shape::ball;
                    a.velocity = {100, 0, 0}, b.velocity = {-100, 0, 0};
                    a.spin = {1, 2, static_cast<float>(start)};
                    const BodyId one = world.add(a), two = world.add(b);
                    const float core = std::max(small, large);
                    Vec3 before = world.where(two).at - world.where(one).at;
                    float nearest = 100;
                    for (int i = 0; i < 20; ++i) {
                        world.step(kStep);
                        const Vec3 now = world.where(two).at - world.where(one).at, way = now - before;
                        const float along = std::clamp(-dot(before, way) / std::max(1e-9f, dot(way, way)), 0.0f, 1.0f);
                        const Vec3 near = before + way * along;
                        nearest = std::min(nearest, std::sqrt(dot(near, near)));
                        before = now;
                    }
                    ++count;
                    // A tenth less than the larger one's half: one that glances off goes round a corner within a step, and this line cuts it.
                    through += nearest < core * 0.9f ? 1 : 0;
                }
            }
        }
    }
    std::println("fast pair: {} of {} meetings at 200 m/s went into each other", through, count);
    CHECK(through == 0);
}

// On a slope a body stays if the slope is less than the friction, and otherwise slides as the formula says.
void test_slope() {
    for (const float friction : {0.3f, 0.7f}) {
        const float slope = 0.5f;  // tan of the angle
        const float angle = std::atan(slope);
        const Quat turn = turn_about({0, 0, 1}, angle);
        World world;
        Setup g = ground({}, {60, 0.5f, 5});
        g.where.turn = turn, g.friction = friction;
        world.add(g);
        Setup s = crate({});
        s.where = {Place{} + turned(turn, {0, 1.0f, 0}), turn};
        s.friction = friction;
        const BodyId id = world.add(s);
        for (int i = 0; i < 120; ++i) {
            world.step(kStep);
        }
        const double way = static_cast<double>(length(world.where(id).at - s.where.at));
        const double formula = friction > slope ? 0 : 9.81 * (std::sin(static_cast<double>(angle)) - static_cast<double>(friction) * std::cos(static_cast<double>(angle))) * 2;
        std::println("slope of 1 in 2, friction {:.1f}: went {:.3f} m in 2 s, the formula says {:.3f}", static_cast<double>(friction), way, formula);
        CHECK(std::abs(way - formula) < 0.03 + formula * 0.02);
    }
}

// Set down with its middle beyond the edge of a block it tips over, falls, and comes to rest flat; with the middle on it, it stays.
void test_tip_over() {
    for (const bool over : {false, true}) {
        World world;
        world.add(ground({0, -0.5, 0}));
        world.add(ground({0, 0.5, 0}, {0.5f, 0.5f, 0.5f}));
        const BodyId id = world.add(crate({over ? 0.6 : 0.4, 1.5, 0}));
        float tipped = 0;
        for (int i = 0; i < 60 * 6; ++i) {
            world.step(kStep);
            tipped = std::max(tipped, 1 - turned(world.where(id).turn, {0, 1, 0}).y);
        }
        const double y = world.where(id).at.y;
        std::println("edge: middle {} the edge: it ends at height {:.3f}", over ? "beyond" : "within", y);
        CHECK(world.asleep(id) && (over ? tipped > 0.5f && std::abs(y - 0.5) < 0.02 : tipped < 1e-3f && std::abs(y - 1.5) < 0.02));
    }
}

void test_bounce_and_balls() {
    World world;
    world.add(ground({0, -0.5, 0}));
    Setup s = crate({0, 2.25, 0}, {0.25f, 0.25f, 0.25f});
    s.solid.shape = Shape::ball;
    s.bounce = 0.8f;
    const BodyId id = world.add(s);
    double top = 0;
    bool hit = false;
    for (int i = 0; i < 80; ++i) {
        world.step(kStep);
        hit = hit || world.velocity(id).y > 0;
        top = hit ? std::max(top, world.where(id).at.y - 0.25) : 0;
    }
    std::println("bounce 0.8 from 2 m: up to {:.2f} m again, the formula says 1.28", top);
    CHECK(std::abs(top - 1.28) < 0.12);
    // A ball pushed along rolls in the end: its speed is 5/7 of the first, and its spin fits.
    World level;
    level.add(ground({0, -0.5, 0}));
    s.where.at = {0, 0.25, 0}, s.velocity = {7, 0, 0}, s.bounce = 0, s.rolling = 0;
    const BodyId ball = level.add(s);
    for (int i = 0; i < 90; ++i) {
        level.step(kStep);
    }
    const float slips = level.spin(ball).z + level.velocity(ball).x / 0.25f;
    std::println("ball: rolls at {:.3f} m/s, the formula says 5; turns {:.2f} radians a second too fast", static_cast<double>(level.velocity(ball).x), static_cast<double>(std::abs(slips)));
    // It lies 2.5 mm in the ground, so it rolls on a radius that is 1 % smaller.
    CHECK(std::abs(level.velocity(ball).x - 5) < 0.05f && std::abs(slips) < 0.3f);
}

void test_waking() {
    World world;
    world.add(ground({0, -0.5, 0}));
    const BodyId low = world.add(crate({0, 0.5, 0})), high = world.add(crate({0, 1.5, 0})), far = world.add(crate({5, 0.5, 0}));
    for (int i = 0; i < 120; ++i) {
        world.step(kStep);
    }
    CHECK(world.awake() == 0 && world.asleep(far));
    CHECK(world.remove(low) && !world.remove(low) && !world.alive(low) && !world.asleep(high) && world.asleep(far));  // only what lay on it
    for (int i = 0; i < 120; ++i) {
        world.step(kStep);
    }
    CHECK(std::abs(world.where(high).at.y - 0.5) < 0.02 && world.asleep(high));
    const BodyId again = world.add(crate({0, 3, 0}));
    CHECK(again.slot == low.slot && !world.alive(low) && world.bodies() == 4);
    int woken = -1;
    for (int i = 0; i < 120 && woken < 0; ++i) {
        world.step(kStep);
        woken = world.asleep(high) ? -1 : i;
    }
    CHECK(woken > 20);  // when it is hit, not before
    world.push(far, {world.mass(far) * 3, 0, 0});
    CHECK(!world.asleep(far) && std::abs(world.velocity(far).x - 3) < 1e-4f);
}

// A heap of 200, thrown together: nobody ends below the ground or deep in another, and twice the same is the same to the last bit.
void test_heap() {
    std::vector<Transform> first;
    for (int run = 0; run < 2; ++run) {
        World world;
        world.add(ground({0, -0.5, 0}, {300, 0.5f, 300}));
        std::vector<BodyId> ids;
        for (int i = 0; i < 200; ++i) {
            Setup s = crate({(i % 4) * 0.9 - 1.5, 1 + i * 0.35, ((i / 4) % 4) * 0.9 - 1.5}, {0.2f + 0.05f * static_cast<float>(i % 5), 0.3f, 0.25f + 0.04f * static_cast<float>(i % 3)});
            s.solid.shape = i % 5 == 0 ? Shape::ball : Shape::box;
            s.where.turn = looking(static_cast<float>(i), static_cast<float>(i % 7) * 0.2f);
            ids.push_back(world.add(s));
        }
        for (int i = 0; i < 60 * 12; ++i) {
            world.step(kStep);
        }
        float deepest = 0;
        for (const World::Contact& c : world.contacts()) {
            for (int k = 0; k < c.count; ++k) {
                deepest = std::min(deepest, c.point[static_cast<std::size_t>(k)].gap);
            }
        }
        for (std::size_t i = 0; i < ids.size(); ++i) {
            const Transform& w = world.where(ids[i]);
            CHECK(w.at.y > 0.15 && std::isfinite(w.at.x));
            if (run == 0) {
                first.push_back(w);
            } else {
                CHECK(w.at == first[i].at && w.turn == first[i].turn);
            }
        }
        if (run == 0) {
            std::println("heap of 200: deepest {:.4f} m in each other, {} still awake after 12 s", static_cast<double>(-deepest), world.awake());
        }
        CHECK(deepest > -0.03f && world.awake() < 20);
    }
}

// The same scene on 1, 4 and 16 threads, to the last bit: 225 towers that are pushed over, and one heap.
void test_threads() {
    std::vector<Transform> first;
    for (const unsigned threads : {1u, 4u, 16u}) {
        Jobs jobs(threads);
        World world;
        world.add(ground({0, -0.5, 0}, {300, 0.5f, 300}));
        std::vector<BodyId> ids;
        for (int i = 0; i < 1000; ++i) {
            Setup s = crate({(i / 4 % 16) * 1.6, 0.5 + i % 4, (i / 4 / 16) * 1.6});
            s.velocity = {static_cast<float>(i % 7) * 0.4f - 1.2f, 0, static_cast<float>(i % 5) * 0.4f - 0.8f};
            if (i >= 900) {
                s.where = {{-8 + (i % 3) * 0.9, 1 + (i - 900) * 0.4, (i / 3 % 3) * 0.9}, looking(static_cast<float>(i), 0.3f)};
                s.solid.shape = i % 5 == 0 ? Shape::ball : Shape::box;
            }
            ids.push_back(world.add(s));
        }
        std::size_t most = 0;
        for (int i = 0; i < 180; ++i) {
            world.step(kStep, threads == 1 ? nullptr : &jobs);
            most = std::max(most, world.contacts().size());
        }
        CHECK(most > 1000);
        for (std::size_t i = 0; i < ids.size(); ++i) {
            const Transform& w = world.where(ids[i]);
            if (threads == 1) {
                first.push_back(w);
            } else {
                CHECK(w.at == first[i].at && w.turn == first[i].turn);
            }
        }
    }
    std::println("threads: 1000 bodies end the same on 1, 4 and 16, to the last bit");
}

// What sleeps may be pushed by something that was still a hair away when the step began. Then it is awake, and has that speed; once it slept on with it, and started
// off when something else woke it, long after.
void test_nobody_sleeps_with_speed() {
    int struck = 0;
    for (int run = 0; run < 40; ++run) {
        World world;
        world.add(ground({0, -0.5, 0}));
        const BodyId sleeper = world.add(crate({0, 0.5, 0}));
        for (int i = 0; i < 60; ++i) {
            world.step(kStep);
        }
        CHECK(world.asleep(sleeper));
        Setup s = crate({-1.2 - run * 0.0021, 0.5, 0}, {0.1f, 0.1f, 0.1f});
        s.solid.shape = Shape::ball, s.velocity = {5, 0, 0}, s.bounce = 1;
        world.add(s);
        for (int i = 0; i < 20; ++i) {
            world.step(kStep);
            CHECK(!world.asleep(sleeper) || (world.velocity(sleeper) == Vec3{} && world.spin(sleeper) == Vec3{}));
            struck += world.asleep(sleeper) ? 0 : 1;
        }
    }
    CHECK(struck > 40);
}

// A safe on a cardboard box: however much heavier what lies on top is, and also if it fell on it, the light ones below give no more than under twenty
// times their weight, 1 cm each. Rollers that are so light still roll: a slab on four of them goes down a slope as the formula says.
void test_heavy_on_light() {
    for (const float times : {20.0f, 200.0f, 1e4f, 1e5f}) {
        for (const int layers : {1, 5}) {
            for (const double falls : {0.0, 1.0}) {
                World world;
                world.add(ground({0, -0.5, 0}));
                std::vector<BodyId> light;
                for (int i = 0; i < layers; ++i) {
                    Setup s = crate({0, 0.25 + i * 0.5, 0}, {0.25f, 0.25f, 0.25f});
                    s.density = 10;
                    light.push_back(world.add(s));
                }
                Setup s = crate({0, layers * 0.5 + 0.5 + falls, 0});
                s.density = 10 * times / 8;
                const BodyId safe = world.add(s);
                double highest = 0;
                for (int i = 0; i < 60 * 8; ++i) {
                    world.step(kStep);
                    highest = std::max(highest, i < 40 ? 0 : world.where(safe).at.y);
                }
                const double sunk = layers * 0.5 + 0.5 - world.where(safe).at.y;
                if (falls == 0) {
                    std::println("{} light crates under something {} times as heavy: it sinks in by {:.1f} mm", layers, times, sunk * 1000);
                }
                CHECK(sunk < 0.01 * (layers + 1) + 0.015 && highest < layers * 0.5 + 0.5 + 0.5 && world.awake() == 0);
                CHECK(std::ranges::all_of(light, [&](BodyId id) { return world.where(id).at.y > 0.24 && std::abs(world.where(id).at.x) < 0.01; }));
            }
        }
    }
    constexpr float kSlope = 0.2f, kRadius = 0.1f;
    World world;
    const Quat slope = turn_about({0, 0, 1}, -kSlope);
    const auto lay = [&](const Solid& solid, Vec3 at, float density) { return world.add({.solid = solid, .where = {Place{} + turned(slope, at), slope}, .density = density, .rolling = 0}); };
    lay({.half = {100, 0.5f, 20}}, {0, -0.5f, 0}, 0);
    for (int i = 0; i < 4; ++i) {
        lay({.shape = Shape::ball, .half = {kRadius, 0, 0}}, {static_cast<float>(i % 2) * 0.8f - 0.4f, kRadius, static_cast<float>(i / 2) * 0.8f - 0.4f}, 500);
    }
    const BodyId slab = lay({.half = {0.9f, 0.1f, 0.9f}}, {0, 3 * kRadius, 0}, 5000);
    for (int i = 0; i < 30; ++i) {
        world.step(kStep);
    }
    // The balls go half as fast as the slab, and each turns as well: 2/5 m r^2.
    const float heavy = world.mass(slab), balls = 4 * 500 * 4.18879f * kRadius * kRadius * kRadius;
    const float wanted = 0.5f * 9.81f * std::sin(kSlope) * (heavy + balls / 2) / (heavy + balls / 4 * 1.4f), is = length(world.velocity(slab));
    std::println("a slab of {:.0f} kg on four rollers of {:.0f} goes {:.3f} m/s after half a second down a slope, the formula says {:.3f}", heavy, balls / 4, is, wanted);
    CHECK(std::abs(is - wanted) < 0.03f * wanted);
}

// Steps of changing length, as of a game that stutters: what stands goes on standing, and what hangs hangs still, since each step begins with the forces of
// the one before and not with its pushes.
void test_uneven_steps() {
    World world;
    world.add(ground({0, -0.5, 0}));
    std::vector<BodyId> all;
    for (int i = 0; i < 5; ++i) {
        all.push_back(world.add(crate({0, 0.5 + i, 0})));
    }
    Setup hook = ground({10, 10, 0}, {0.1f, 0.1f, 0.1f});
    BodyId last = world.add(hook);
    for (int i = 0; i < 4; ++i) {
        const BodyId link = world.add(crate({10, 9.5 - i, 0}, {0.1f, 0.4f, 0.1f}));
        world.connect({.a = last, .b = link, .at = {10, 10.0 - i, 0}});
        all.push_back(last = link);
    }
    float fastest = 0;
    for (int i = 0; i < 240; ++i) {
        world.step(i < 120 || i % 2 == 0 ? kStep : kStep / 4);
        for (const BodyId id : all) {
            fastest = i < 120 ? 0 : std::max(fastest, length(world.velocity(id)));
            world.wake(id);
        }
    }
    std::println("with steps that are now whole, now a quarter as long, a tower and a chain move with {:.4f} m/s at most", fastest);
    CHECK(fastest < 0.005f);
}

// How many fit into the 2 ms for physics. Not a check: a busy computer would fail it.
void bench() {
    for (const unsigned threads : {1u, 4u, 8u}) {
        Jobs jobs(threads);
        std::println("{} threads", threads);
        for (const int side : {5, 10, 14, 20}) {
            World world;
            world.add(ground({0, -0.5, 0}, {200, 0.5f, 200}));
            for (int x = 0; x < side; ++x) {
                for (int z = 0; z < side; ++z) {
                    for (int y = 0; y < 5; ++y) {
                        world.add(crate({x * 1.5 + 0.02 * y, 0.55 + y * 1.02, z * 1.5}));
                    }
                }
            }
            std::vector<double> times;
            for (int i = 0; i < 40; ++i) {
                const auto start = std::chrono::steady_clock::now();
                world.step(kStep, &jobs);
                times.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
            }
            std::ranges::sort(times);
            std::println("{} boxes in towers of 5, all awake ({}): {:.2f} ms a step, longest {:.2f}", side * side * 5, world.awake(), times[20], times.back());
        }
    }
}

// What stands about must cost next to nothing, however much of it there is.
void bench_standing() {
    for (const int side : {0, 71, 142}) {
        World world;
        world.add(ground({0, -0.5, 0}, {400, 0.5f, 400}));
        for (int i = 0; i < side * side; ++i) {
            Setup post;
            post.solid.half = {0.3f, 1, 0.3f}, post.where.at = {(i % side - side / 2) * 2.0, 1, (i / side - side / 2) * 2.0}, post.density = 0;
            world.add(post);
        }
        for (int i = 0; i < 100; ++i) {
            world.add(crate({i % 10 * 4 + 0.9, 3, i / 10 * 4 + 0.9}));
        }
        std::vector<double> times;
        for (int i = 0; i < 60; ++i) {
            const auto start = std::chrono::steady_clock::now();
            world.step(kStep);
            times.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        }
        std::ranges::sort(times);
        std::println("100 crates fall among {} posts: {:.3f} ms a step, longest {:.3f}", side * side, times[30], times.back());
    }
}

// A shot between two posts touches neither: it must fly on as if they were not there.
void test_fast_past_posts() {
    int shots = 0, pushed = 0;
    float most = 0;
    for (const Shape shape : {Shape::box, Shape::ball, Shape::capsule}) {
        for (const float speed : {20.0f, 60.0f, 300.0f, 900.0f}) {
            for (int from = 0; from < 7; ++from) {
                World world(Rules{.gravity = {}});
                for (const double z : {-0.9, 0.9}) {
                    Setup post;
                    post.solid.half = {0.08f, 0.9f, 0.08f}, post.where = {{0, 0, z}, turn_about({0, 1, 0}, 0.3f * static_cast<float>(from))}, post.density = 0;
                    world.add(post);
                }
                Setup shot;
                shot.solid = {.shape = shape, .half = {0.15f, 0.15f, 0.15f}}, shot.where = {{-8.1 - from * 0.71, 0.1, from * 0.07}, {}}, shot.velocity = {speed, 0, 0};
                const BodyId id = world.add(shot);
                for (int i = 0; i < 60; ++i) {
                    world.step(1.0f / 60);
                }
                const Vec3 off = world.velocity(id) - shot.velocity;
                most = std::max(most, std::sqrt(dot(off, off)));
                ++shots, pushed += dot(off, off) > 0 ? 1 : 0;
            }
        }
    }
    std::println("fast past posts: {} of {} shots at up to 900 m/s were pushed, by {:.2f} m/s at most", pushed, shots, most);
    CHECK(pushed == 0);
}

}  // namespace

int main(int count, char** words) {
    if (count > 1 && std::string_view(words[1]) == "bench") {
        bench();
        bench_standing();
        return 0;
    }
    test_fall();
    test_spin();
    test_stack();
    test_slide_over_blocks();
    test_fast();
    test_fast_pair();
    test_fast_past_posts();
    test_slope();
    test_tip_over();
    test_bounce_and_balls();
    test_waking();
    test_heap();
    test_threads();
    test_nobody_sleeps_with_speed();
    test_heavy_on_light();
    test_uneven_steps();
    std::println("rigid bodies: all good");
}

// Water that bodies float in: how much of them is under it, against sums over many small parts and against formulas; how deep they lie, how fast
// they sink, which way up they come to rest, and that it all ends the same on any number of threads.
#include "engine/rigid/effects/pool.hpp"

#include <chrono>
#include <cmath>
#include <numbers>
#include <print>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60, kPi = std::numbers::pi_v<float>;
const PoolSetup kLake{.low = {-50, -30, -50}, .high = {50, 0, 50}};

BodyId put(World& world, const Solid& solid, Place at, float density, Quat turn = {}) {
    Setup s;
    s.solid = solid, s.where = {at, turn}, s.density = density;
    return world.add(s);
}
void run(World& world, Pool& pool, float seconds, Jobs* jobs = nullptr) {
    for (int i = 0; i < static_cast<int>(seconds / kStep + 0.5f); ++i) {
        pool.act(world, kStep);
        world.step(kStep, jobs);
    }
}

bool inside(const Solid& s, Vec3 p) {
    if (s.shape == Shape::ball) {
        return length(p) < s.half.x;
    }
    if (s.shape == Shape::capsule) {
        const float beyond = std::max(std::abs(p.y) - s.half.y, 0.0f);
        return p.x * p.x + p.z * p.z + beyond * beyond < s.half.x * s.half.x;
    }
    return std::abs(p.x) < s.half.x && std::abs(p.y) < s.half.y && std::abs(p.z) < s.half.z;
}

void test_under() {
    Dice dice(11);
    float worst_volume = 0, worst_middle = 0, worst_capsule = 0;  // the last: as a share of its length, for it is summed up in slices
    for (int i = 0; i < 150; ++i) {
        const auto between = [&](float low, float high) { return low + (high - low) * static_cast<float>(dice.next(10'000)) / 10'000; };
        const Solid solid{.shape = static_cast<Shape>(i % 3), .half = {between(0.2f, 1), between(0.2f, 1), between(0.2f, 1)}};
        const Vec3 axis{between(-1, 1), between(-1, 1), 1.01f};
        const Quat turn = i % 5 == 0 ? Quat{} : turn_about(axis * (1 / length(axis)), between(-3, 3));  // also exactly upright
        const float level = between(-1.2f, 1.2f);
        const Vec3 wide = solid.shape == Shape::box ? solid.half : solid.shape == Shape::ball ? Vec3{solid.half.x, solid.half.x, solid.half.x} : Vec3{solid.half.x, solid.half.x + solid.half.y, solid.half.x};
        constexpr int kEdge = 70;
        const Vec3 cell = wide * (2.0f / kEdge);
        double count = 0, x = 0, y = 0, z = 0;
        for (int a = 0; a < kEdge; ++a) {
            for (int b = 0; b < kEdge; ++b) {
                for (int c = 0; c < kEdge; ++c) {
                    const Vec3 own{(static_cast<float>(a) + 0.5f) * cell.x - wide.x, (static_cast<float>(b) + 0.5f) * cell.y - wide.y, (static_cast<float>(c) + 0.5f) * cell.z - wide.z};
                    if (const Vec3 p = turned(turn, own); p.y < level && inside(solid, own)) {
                        ++count, x += static_cast<double>(p.x), y += static_cast<double>(p.y), z += static_cast<double>(p.z);
                    }
                }
            }
        }
        const Under found = under(solid, turn, level);
        const float summed = static_cast<float>(count) * cell.x * cell.y * cell.z, all = volume(solid);
        worst_volume = std::max(worst_volume, std::abs(found.volume - summed) / all);
        if (summed > 0.05f * all) {
            const Vec3 middle{static_cast<float>(x / count), static_cast<float>(y / count), static_cast<float>(z / count)};
            const float off = length(found.middle - middle);
            if (solid.shape == Shape::capsule) {
                worst_capsule = std::max(worst_capsule, off / (2 * wide.y));
            } else {
                worst_middle = std::max(worst_middle, off);
            }
        }
    }
    std::println("under water: at most {:.4f} of a body too much or too little, its middle at most {:.1f} mm off, of a capsule {:.4f} of its length", worst_volume, worst_middle * 1000, worst_capsule);
    CHECK(worst_volume < 0.015f && worst_middle < 0.008f && worst_capsule < 0.015f);  // the sums themselves are only good to about 1 in 100
    for (const Shape shape : {Shape::box, Shape::ball, Shape::capsule}) {
        const Solid s{.shape = shape, .half = {0.4f, 0.3f, 0.5f}};
        CHECK(under(s, {}, 5).volume > 0.995f * volume(s) && under(s, {}, 5).volume < 1.005f * volume(s) && length(under(s, {}, 5).middle) < 1e-3f);
        CHECK(under(s, {}, -5).volume == 0);
    }
}

// As deep as its weight asks for, and then it is still and sleeps.
void test_draught() {
    for (const float density : {5.0f, 100.0f, 300.0f, 700.0f, 950.0f}) {
        World world;
        Pool pool(kLake);
        const BodyId plank = put(world, {.half = {1, 0.15f, 1.5f}}, {0, 0.5, 0}, density), beach = put(world, {.shape = Shape::ball, .half = {0.3f, 0, 0}}, {5, 1, 0}, density);
        run(world, pool, 25);
        const float deep = 0.15f - static_cast<float>(world.where(plank).at.y), wanted = 0.3f * density / 1000;
        const float ball_under = under({.shape = Shape::ball, .half = {0.3f, 0, 0}}, {}, -static_cast<float>(world.where(beach).at.y)).volume / volume({.shape = Shape::ball, .half = {0.3f, 0, 0}});
        std::println("{} kg a cubic metre: a plank lies {:.1f} mm deep, {:.1f} by its weight; of a ball {:.3f} is under water", density, deep * 1000, wanted * 1000, ball_under);
        // Whoever is slower than 5 cm a second for half a second falls asleep where they are, so the last small bob is left over.
        const float bob = 0.05f * std::sqrt(wanted / 9.81f);
        CHECK(std::abs(deep - wanted) < 0.0005f + bob && std::abs(ball_under - density / 1000) < 0.03f);  // a ball almost under water has hardly any surface left to hold it, and bobs the most
        CHECK(world.asleep(plank) && world.asleep(beach));
    }
}

// Where drag is as strong as what pulls: v = sqrt(2 (body - water) g V / (water C A)). The slow part of the drag takes a little off that.
void test_sinks() {
    World world;
    Pool pool({.low = {-50, -500, -50}, .high = {50, 0, 50}});
    const float radius = 0.2f, area = kPi * radius * radius;
    const Solid ball{.shape = Shape::ball, .half = {radius, 0, 0}};
    const BodyId iron = put(world, ball, {0, -1, 0}, 7800), cork = put(world, ball, {5, -400, 0}, 200);
    run(world, pool, 10);
    const auto formula = [&](float density) {  // with whole, the mass that is slowed: a v^2 + b v = c
        const float a = 0.5f * 1000 * 0.47f * area, b = 1.5f * 500 * volume(ball), c = std::abs(density - 1000) * 9.81f * volume(ball);
        return (std::sqrt(b * b + 4 * a * c) - b) / (2 * a);
    };
    const float sinks = -world.velocity(iron).y, rises = world.velocity(cork).y;
    std::println("a ball of iron sinks at {:.3f} m/s, by the formula {:.3f}; one of cork rises at {:.3f}, by the formula {:.3f}", sinks, formula(7800), rises, formula(200));
    CHECK(std::abs(sinks - formula(7800)) < 0.02f * sinks && std::abs(rises - formula(200)) < 0.02f * rises);
    // At the very beginning a ball in water starts slower than its lift alone would have it, since it has to push water out of its way.
    World fresh;
    const BodyId let_go = put(fresh, ball, {0, -100, 0}, 200);
    pool.act(fresh, kStep), fresh.step(kStep);
    const float begins = fresh.velocity(let_go).y / kStep, wanted = 800.0f / 700 * 9.81f;
    CHECK(std::abs(begins - wanted) < 0.02f * wanted);
}

// A square log that weighs half as much as water does not lie flat: it turns until an edge points down. A light one lies flat. (Archimedes;
// for a square one the limits are 0.211 and 0.789.)
void test_turns_over() {
    const auto leans = [](float density) {
        World world;
        Pool pool(kLake);
        const BodyId log = put(world, {.half = {0.3f, 0.3f, 3}}, {0, 0, 0}, density, turn_about({0, 0, 1}, 0.05f));
        run(world, pool, 40);
        const Vec3 up = turned(world.where(log).turn, {0, 1, 0});
        const float angle = std::atan2(std::abs(up.x), std::abs(up.y)) * 180 / kPi;
        return std::min(angle, 90 - angle);
    };
    const float light = leans(100), half = leans(500), heavy = leans(900);
    std::println("a square log leans by {:.1f} degrees at a tenth of water's weight, {:.1f} at half, {:.1f} at nine tenths", light, half, heavy);
    CHECK(light < 1 && heavy < 1 && half > 44);
    // A post thrown in upright falls over and floats along the water.
    World world;
    Pool pool(kLake);
    const BodyId post = put(world, {.shape = Shape::capsule, .half = {0.15f, 1, 0}}, {0, 1, 0}, 500, turn_about({0, 0, 1}, 0.02f));
    run(world, pool, 25);
    CHECK(std::abs(turned(world.where(post).turn, {0, 1, 0}).y) < 0.02f && world.asleep(post));
}

void test_river_and_tide() {
    World world;
    PoolSetup setup = kLake;
    setup.flow = {2, 0, 0};
    Pool river(setup);
    const BodyId crate = put(world, {.half = {0.5f, 0.5f, 0.5f}}, {-40, 0, 0}, 400);
    run(world, river, 15);
    CHECK(std::abs(world.velocity(crate).x - 2) < 0.02f);
    CHECK(river.wet().size() == 1 && river.wet()[0].body == crate && std::abs(river.wet()[0].under - 0.4f) < 0.02f && length(river.wet()[0].past) < 0.1f);
    run(world, river, 40);
    CHECK(world.where(crate).at.x > 50 && world.where(crate).at.y < -10);  // the river ends there, and it falls

    World harbour;
    Pool sea(kLake);
    const BodyId boat = put(harbour, {.half = {1, 0.4f, 2}}, {0, 0, 0}, 300);
    run(harbour, sea, 20);
    CHECK(harbour.asleep(boat));
    const double before = harbour.where(boat).at.y;
    PoolSetup high = kLake;
    high.high.y = 2;
    sea.change(high);
    run(harbour, sea, 20);
    CHECK(std::abs(harbour.where(boat).at.y - before - 2) < 0.002 && harbour.asleep(boat));
}

// What floats and carries something steady besides sleeps as well, and stays asleep: the water leaves sleepers alone, and that is no change of what
// pushes them. A wind that does change wakes it.
void test_steady_force_afloat() {
    for (const Vec3 steady : {Vec3{6, 0, 2}, {0, -500, 0}}) {  // a breeze; a load
        World world;
        Pool pool(kLake);
        const BodyId crate = put(world, {.half = {0.5f, 0.5f, 0.5f}}, {0, 0, 0}, 300);
        const auto awake = [&](float seconds, Vec3 force) {
            int steps = 0;
            for (int i = 0; i < static_cast<int>(seconds / kStep + 0.5f); ++i) {
                pool.act(world, kStep);
                world.carry(crate, force, {});
                world.step(kStep);
                steps += world.asleep(crate) ? 0 : 1;
            }
            return steps;
        };
        awake(25, steady);
        CHECK(world.asleep(crate));
        const Place rests = world.where(crate).at;
        const int woken = awake(20, steady);
        std::println("a crate afloat with {} N aside and {} N down is awake for {} of 1200 steps once it sleeps", steady.x, -steady.y, woken);
        CHECK(woken == 0 && world.where(crate).at == rests);
        CHECK(awake(0.5f, steady * 20) == 30);
    }
}

// What is struck while it sleeps has its lift in that same step: it floats on as deep as before, and does not first fall as if there were no water. The same
// with a push between the water's turn and the step.
void test_struck_afloat() {
    for (const bool by_ball : {true, false}) {
        World world;
        Pool pool(kLake);
        const BodyId raft = put(world, {.half = {1, 0.3f, 1}}, {0, 0, 0}, 500);
        run(world, pool, 20);
        CHECK(world.asleep(raft));
        if (by_ball) {
            Setup s;
            s.solid = {.shape = Shape::ball, .half = {0.1f, 0, 0}}, s.where = {{-1.5, 0.15, 0}, {}}, s.density = 1000, s.velocity = {8, 0, 0}, s.friction = 0;
            world.add(s);
        }
        float falls = 0;
        int steps = 0;
        for (int i = 0; i < 30 && steps < 3; ++i) {
            pool.act(world, kStep);
            if (!by_ball && i == 0) {
                world.push(raft, {100, 0, 0});
            }
            world.step(kStep);
            steps += world.asleep(raft) ? 0 : 1;
            falls = std::max(falls, std::abs(world.velocity(raft).y));
        }
        std::println("a raft that sleeps afloat and is {}: {:.4f} m/s up or down in its first steps; without lift one step makes 0.1635", by_ball ? "struck" : "pushed", falls);
        CHECK(steps == 3 && falls < 0.02f);
    }
}

// On the bottom it presses with its own weight less the lift.
void test_on_the_bottom() {
    World world;
    Pool pool(kLake);
    put(world, {.half = {5, 0.5f, 5}}, {0, -5.5, 0}, 0);
    const Solid stone{.half = {0.5f, 0.5f, 0.5f}};
    put(world, stone, {0, -4.4, 0}, 1500);
    run(world, pool, 1.5f);
    float push = 0;
    for (const World::Contact& c : world.contacts()) {
        for (int i = 0; i < c.count; ++i) {
            push += c.point[static_cast<std::size_t>(i)].push;
        }
    }
    const float presses = push / (kStep / 4);
    std::println("a stone that weighs {:.0f} N presses on the bottom with {:.0f} N, by Archimedes {:.0f}", 1500 * 9.81f, presses, 500 * 9.81f);
    CHECK(std::abs(presses - 500 * 9.81f) < 0.03f * 500 * 9.81f);
}

void test_crowd() {
    const auto end = [](unsigned threads, double& took) {
        Jobs jobs(threads);
        World world;
        Pool pool(kLake);
        std::vector<BodyId> all;
        Dice dice(3);
        for (int i = 0; i < 1000; ++i) {
            const Solid s{.shape = static_cast<Shape>(i % 3), .half = {0.3f, 0.25f, 0.4f}};
            all.push_back(put(world, s, {static_cast<double>(i % 20) - 10, 0.5 + static_cast<double>(i / 400) * 1.2, static_cast<double>(i / 20 % 20) - 10}, 100 + static_cast<float>(dice.next(1300))));
        }
        double pools = 0;
        for (int i = 0; i < 240; ++i) {
            const auto from = std::chrono::steady_clock::now();
            pool.act(world, kStep);
            pools += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
            world.step(kStep, &jobs);
        }
        took = pools / 240;
        std::vector<Transform> places;
        for (const BodyId id : all) {
            places.push_back(world.where(id));
        }
        return places;
    };
    double one = 0, many = 0;
    const std::vector<Transform> a = end(1, one), b = end(8, many);
    bool same = true;
    for (std::size_t i = 0; i < a.size(); ++i) {
        same = same && a[i].at == b[i].at && a[i].turn == b[i].turn;
    }
    std::println("1000 bodies in the water: {:.2f} ms a step for it", one);
    CHECK(same);
}

}  // namespace

int main() {
    test_under();
    test_draught();
    test_sinks();
    test_turns_over();
    test_river_and_tide();
    test_steady_force_afloat();
    test_struck_afloat();
    test_on_the_bottom();
    test_crowd();
    std::println("pool_test: all good");
}

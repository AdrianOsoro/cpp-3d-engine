// Nothing is slowed, cut short or given up in secret: a scene for each limit, which a game's world counts and an exact one does without, or refuses.
#include <algorithm>
#include <cmath>
#include <limits>
#include <print>
#include <vector>

#include "engine/base/fixed_steps.hpp"
#include "engine/base/jobs.hpp"
#include "engine/rigid/breaking/breakable.hpp"
#include "engine/rigid/effects/zones.hpp"
#include "engine/rigid/people/walker.hpp"
#include "engine/rigid/shapes/outline.hpp"
#include "engine/rigid/vehicles/car.hpp"
#include "engine/rigid/vehicles/tyre.hpp"
#include "engine/rigid/world/world.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/rigid_land.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60;

Setup box(Place at, Vec3 half, float density = 500) { return {.solid = {.half = half}, .where = {at, {}}, .density = density}; }
Setup floor() { return box({0, -0.5, 0}, {50, 0.5f, 50}, 0); }

// The limit that an exact world throws while `action` runs, or kCount.
template <typename Action>
Limit thrown(const Action& action) {
    try {
        action();
    } catch (const LimitHit& hit) {
        CHECK(hit.report.of(hit.limit).last > 0 && std::string_view(hit.what()).contains(name_of(hit.limit)));
        return hit.limit;
    }
    return Limit::kCount;
}

void test_quiet() {
    World world;
    world.add(floor());
    for (int i = 0; i < 5; ++i) {
        world.add(box({0, 0.5 + i, 0}, {0.5f, 0.5f, 0.5f}));
    }
    for (int i = 0; i < 20; ++i) {
        world.step(kStep);
    }
    CHECK(world.report().clean() && world.report().text().empty());
}

// A whirling body is slowed in a game and not in an exact world. One that hangs on a joint cannot be turned in many goes: refused.
void test_spin() {
    for (const bool exact : {false, true}) {
        World world({.gravity = {}, .exact = exact});
        Setup s = box({}, {0.1f, 0.1f, 0.1f});
        s.spin = {0, 1e5f, 0};
        const BodyId id = world.add(s);
        CHECK(thrown([&] { world.step(kStep); }) == Limit::kCount);
        const Told& told = world.report().of(Limit::spin);
        if (exact) {
            CHECK(told.all == 0 && std::abs(world.spin(id).y / 1e5f - 1) < 1e-5f);
        } else {
            CHECK(told.last == 1 && told.all == 1 && told.body == id && std::abs(told.most / 1e5 - 1) < 1e-3 && world.slowed() == 1 && !world.report().clean());
            world.step(kStep);
            CHECK(told.last == 0 && told.all == 1);
        }
    }
    for (const bool exact : {false, true}) {
        World world({.gravity = {}, .exact = exact});
        const BodyId other = world.add(box({0, 1, 0}, {0.1f, 0.1f, 0.1f}));
        Setup s = box({0, 0, 0}, {0.1f, 0.1f, 0.1f});
        s.spin = {0, 2000, 0};
        world.connect({.a = other, .b = world.add(s), .at = {}});
        CHECK(thrown([&] { world.step(kStep); }) == (exact ? Limit::spin : Limit::kCount));
        CHECK(world.report().of(Limit::spin).last == 1);
    }
}

// Two crates that begin 90 cm in each other: a game pushes them apart gently, an exact world as its springs say.
void test_push_out() {
    float fastest[2] = {};
    for (const bool exact : {false, true}) {
        World world({.gravity = {}, .exact = exact});
        world.add(box({}, {0.5f, 0.5f, 0.5f}, 0));
        const BodyId id = world.add(box({0, 0.1, 0}, {0.5f, 0.5f, 0.5f}));
        world.step(kStep);
        const Told& told = world.report().of(Limit::push_out);
        CHECK((exact ? told.all == 0 : told.last == 1 && told.most > 3 && told.body == id));
        CHECK(world.report().of(Limit::deep).last == 1 && std::abs(world.report().of(Limit::deep).most - 0.9) < 1e-4);  // that only says how it is
        fastest[exact ? 1 : 0] = static_cast<float>(world.where(id).at.y);
    }
    CHECK(fastest[1] > fastest[0] + 0.02f);
}

// Seventy crates on each other: after 64 a game stops handing on what each bears.
void test_layers() {
    for (const bool exact : {false, true}) {
        World world({.exact = exact});
        world.add(floor());
        world.add(box({5, 0.1, 0}, {0.1f, 0.1f, 0.1f})), world.add(box({5, 0.6, 0}, {0.4f, 0.4f, 0.4f}));  // few, but with much on the lower one: it is not about these
        const BodyId lowest = world.add(box({0, 0.1, 0}, {0.4f, 0.1f, 0.4f}));
        for (int i = 1; i < 70; ++i) {
            world.add(box({0, 0.1 + 0.2 * i, 0}, {0.4f, 0.1f, 0.4f}));
        }
        CHECK(thrown([&] { world.step(kStep); }) == Limit::kCount);
        CHECK((world.report().of(Limit::layers).last == 1) == !exact && world.report().of(Limit::burdened).last > 0);
        CHECK(exact || world.report().of(Limit::layers).body.slot >= lowest.slot);
    }
}

// A plate of 0.2 mm that flies 20 m in a step: looked at every 0.1 mm that would be too often for a game.
void test_way() {
    for (const bool exact : {false, true}) {
        World world({.gravity = {}, .exact = exact});
        world.add(box({10, -0.4, 0}, {1, 0.5f, 1}, 0));
        Setup s = box({}, {0.1f, 0.0001f, 0.1f});
        s.velocity = {1200, 30, 0};  // towards its side, and then just over it
        world.add(s);
        CHECK(thrown([&] { world.step(kStep); }) == Limit::kCount);
        CHECK((world.report().of(Limit::way).last == 1) == !exact);
    }
    World world({.gravity = {}});
    Zones zones;
    zones.add({.shape = Shape::box, .half = {1, 0.5f, 1}}, {{10, 0.5002, 0}, {}});
    Setup s = box({}, {0.1f, 0.0001f, 0.1f});
    s.velocity = {1200, 0, 0};
    world.add(s);
    world.step(kStep);
    zones.look(world);
    CHECK(zones.coarse() == 1);
}

void test_not_finite() {
    for (const bool exact : {false, true}) {
        World world({.exact = exact});
        world.add(floor());
        const BodyId id = world.add(box({0, 5, 0}, {0.5f, 0.5f, 0.5f}));
        world.step(kStep);
        world.push(id, {std::numeric_limits<float>::infinity(), 0, 0});
        CHECK(thrown([&] { world.step(kStep); }) == (exact ? Limit::not_finite : Limit::kCount));
        CHECK(world.report().of(Limit::not_finite).last == 1 && world.report().of(Limit::not_finite).body == id);
    }
}

// A hole with sides all round, narrower below: each side turns the walker to the next, and after six it is told how far it did not get.
void test_walker() {
    for (const bool exact : {false, true}) {
        World world({.exact = exact});
        int told = 0;
        Limit hit = Limit::kCount;
        for (int k = 0; k < 64; ++k) {
            const float round = static_cast<float>(k) * 0.0981748f;
            world.add({.solid = {.half = {0.4f, 2, 0.1f}}, .where = {{1.2 * std::sin(round), 1, 1.2 * std::cos(round)}, turn_about({0, 1, 0}, round) * turn_about({1, 0, 0}, 0.3f)}, .density = 0});
        }
        Walker w({0, 0, 0});
        for (int i = 0; i < 600 && hit == Limit::kCount; ++i) {
            const float way = static_cast<float>(i) * 0.37f;
            hit = thrown([&] {
                w.step(world, {.velocity = {30 * std::sin(way), 0, 30 * std::cos(way)}}, kStep);
                world.step(kStep);
            });
            told += static_cast<int>(world.report().of(Limit::walker).last);
        }
        std::println("a walker thrown about in a funnel met too many walls {} times, {:.3f} m short at most", told, world.report().of(Limit::walker).most);
        CHECK(told > 0 && hit == (exact ? Limit::walker : Limit::kCount));
    }
}

// It stands in a funnel, and whether there is a way down is only a question: nothing is told of ways that nobody goes.
void test_walker_stands() {
    World world({.exact = true});
    for (int k = 0; k < 24; ++k) {
        const float round = static_cast<float>(k) * 0.2617994f;
        world.add({.solid = {.half = {0.6f, 2, 0.1f}}, .where = {{1.2 * std::sin(round), 1, 1.2 * std::cos(round)}, turn_about({0, 1, 0}, round) * turn_about({1, 0, 0}, 0.7f)}, .density = 0});
    }
    Walker w({0.05, 3, 0.03});
    Limit hit = Limit::kCount;
    std::size_t told = 0;
    for (int i = 0; i < 600; ++i) {
        const Place was = w.feet();
        hit = thrown([&] {
            w.step(world, {}, kStep);
            world.step(kStep);
        });
        told += i > 300 && hit == Limit::walker ? 1 : 0;
        CHECK(i < 300 || length(w.feet() - was) < 1e-5f);
    }
    std::println("a walker that stands in a funnel was told {} times in five seconds", told);
    CHECK(told == 0);
}

// A plank of 20 m and a fifth of a millimetre, in two hundred pieces: what each seam bears is not found in the rounds that there are.
void test_breaking() {
    for (const bool exact : {false, true}) {
        World world({.exact = exact});
        BreakPlan plan;
        add_beam(plan, {0, 2, 0}, {20, 2, 0}, {0, 1, 0}, 2e-4f, 2e-4f, 200, {1e20f, 1e20f, 1e20f});
        plan.parts[0].held = true;
        Breakable beam(world, plan);
        world.step(kStep);
        CHECK(thrown([&] { beam.act(world); }) == (exact ? Limit::breaking : Limit::kCount));
        if (!exact) {
            world.step(kStep);
        }
        const Told& told = world.report().of(Limit::breaking);
        CHECK(told.last == 1 && told.most > 0.1 && told.body == world.whole(beam.body(0)));
    }
}

// Its search is over after about five looks wherever a car can come to, so nothing is told there. Of three million tyres with any numbers from a millionth of a millionth to a
// million none needed all thirty looks, so that the search itself is told cannot be shown; what can be is that a tyre whose numbers are none is told.
void test_tyre() {
    for (const float along : {1e-3f, 1.0f, 50.0f, 500.0f}) {
        for (const float gives : {1e-6f, 1e-3f, 1.0f}) {
            for (const float most : {1e-3f, 1.0f, 1000.0f}) {
                for (const float rolls : {0.0f, 10.0f, 100.0f}) {
                    CHECK(tyre_pull({along, along / 3, gives, gives * 2}, most, rolls).wrong == 0);
                }
            }
        }
    }
    CHECK(tyre_pull({std::numeric_limits<float>::quiet_NaN(), 1, 1, 1}, 1, 1).wrong == 1);
}

// Four wheels take turns until they agree, ten times at most. A car as light as cork on a bumpy road needs more. An exact world takes a thousand, so it
// comes farther, and throws when they still do not agree.
void test_wheels() {
    int first[2] = {};  // step in which it was told
    for (const bool exact : {false, true}) {
        World world({.exact = exact});
        rigid_land::add_land(world, [](float x, float z) { return 0.15f * std::sin(x * 1.3f) * std::sin(z * 1.1f); });
        const BodyId body = world.add({.solid = {.half = {0.85f, 0.5f, 2}}, .where = {{0, 0.9, 20}, {}}, .velocity = {0, 0, -15}, .density = 20});
        CarPlan plan = small_car();
        plan.keeps_grip = false;
        Car car(world, body, plan);
        Limit hit = Limit::kCount;
        int i = 0;
        for (; i < 120 && world.report().of(Limit::wheels).all == 0 && hit == Limit::kCount; ++i) {
            hit = thrown([&] {
                car.drive(world, {.brake = i % 40 > 20 ? 1.0f : 0.0f, .steer = i % 30 > 15 ? 1.0f : -1.0f}, kStep);
                world.step(kStep);
            });
        }
        first[exact ? 1 : 0] = i;
        const Told& told = world.report().of(Limit::wheels);
        std::println("wheels of a car of {:.0f} kg did not agree in step {}: {:.3f} newton seconds", world.mass(body), i, told.most);
        CHECK(exact ? hit == (told.all == 0 ? Limit::kCount : Limit::wheels) : hit == Limit::kCount && told.all == 1 && told.body == body);
    }
    CHECK(first[1] > first[0]);
}

// An outline of eight corners holds all that two boxes or a box and a triangle make. One more, and it says so.
void test_outline() {
    Outline eight;
    eight.count = 8;
    for (std::size_t i = 0; i < 8; ++i) {
        const float round = static_cast<float>(i) * 0.785398f;
        eight.corner[i] = {{std::cos(round), 0, std::sin(round)}, 0, 0};
    }
    CHECK(!cut(eight, {1, 0, 0}, 2, 4).full && !cut(eight, {1, 0, 0}, 0.5f, 4).full);
    CHECK(cut(eight, {1, 0, 0}, 0.9f, 4).full);
}

// What only says how good it is: a joint that gapes, and what sleep takes away. Exact worlds do not sleep.
void test_measures() {
    for (const bool exact : {false, true}) {
        World world({.exact = exact});
        world.add(floor());
        Setup s = box({0, 0.5, 0}, {0.5f, 0.5f, 0.5f});
        s.velocity = {0.015f, 0, 0}, s.friction = 0;  // so slow that it counts as still
        const BodyId id = world.add(s);
        for (int i = 0; i < 60; ++i) {
            world.step(kStep);
        }
        const Told& told = world.report().of(Limit::fell_asleep);
        CHECK(world.asleep(id) == !exact && (exact ? told.all == 0 : told.all == 1 && std::abs(told.sum - 0.5 * 500 * 0.015 * 0.015) < 1e-3));
        CHECK(world.report().clean());
    }
    World world;
    const BodyId nail = world.add(box({0, 5, 0}, {0.1f, 0.1f, 0.1f}, 0)), load = world.add(box({0, 4, 0}, {0.1f, 0.1f, 0.1f}));
    world.connect({.a = nail, .b = load, .at = {0, 5, 0}});
    world.step(kStep);
    CHECK(world.report().of(Limit::joint_open).all == 0);
    world.push(load, {0, -2000, 0});
    world.step(kStep);
    CHECK(world.report().of(Limit::joint_open).last == 1 && world.report().of(Limit::joint_open).most > 0.01);
    std::println("{}", world.report().text());
}

// A world of any kind tells the same with any number of threads.
void test_threads() {
    std::string first;
    for (const unsigned threads : {1u, 3u, 16u}) {
        Jobs jobs(threads);
        World world;
        world.add(floor());
        for (int i = 0; i < 200; ++i) {
            Setup s = box({i % 20 * 2.0, 0.3 + i % 3, i / 20 * 2.0}, {0.5f, 0.4f, 0.5f});
            s.spin = {0, i % 7 == 0 ? 5000.0f + static_cast<float>(i) : 0, 0};
            world.add(s);
        }
        std::string all;
        for (int i = 0; i < 60; ++i) {
            world.step(kStep, &jobs);
            all += world.report().text();
        }
        first = first.empty() ? all : first;
        CHECK(!all.empty() && all == first);
    }
}

void test_exact_steps() {
    FixedSteps steps(0.25, 4);
    int taken = 0;
    steps.run(1000, [&](double seconds) { taken += seconds == 0.25 ? 1 : 0; });
    CHECK(taken == 1000 && steps.dropped() == 0 && steps.share() == 0);
}

}  // namespace

int main() {
    test_quiet();
    test_spin();
    test_push_out();
    test_layers();
    test_way();
    test_not_finite();
    test_walker();
    test_walker_stands();
    test_breaking();
    test_tyre();
    test_wheels();
    test_outline();
    test_measures();
    test_threads();
    test_exact_steps();
    std::println("what the world could not do is told: all good");
}

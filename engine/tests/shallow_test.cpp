// Shallow water against what is known of it on paper: a lake lies still, no water is lost, waves in a trough and in a bowl swing as fast as they should, a
// broken dam runs out as Ritter and Stoker worked out, a raft lies as deep as it weighs and lifts the water by that much, and it all ends the same on any
// number of threads and on any computer. With the word "bench" it says how long a step takes.
#include "engine/rigid/effects/shallow.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <memory>
#include <numbers>
#include <print>
#include <stdexcept>
#include <string_view>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/rigid/shapes/hull.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60;
constexpr double kGravity = 9.81;

template <typename Height>
ShallowWater water_on(const ShallowSetup& setup, Height height) {
    std::vector<float> ground;
    for (int z = 0; z < setup.deep; ++z) {
        for (int x = 0; x < setup.wide; ++x) {
            ground.push_back(height(x, z));
        }
    }
    return ShallowWater(setup, ground);
}
float between(Dice& dice, float low, float high) { return low + (high - low) * static_cast<float>(dice.next(10'000)) / 10'000; }

float fastest(const ShallowWater& w) {
    float most = 0;
    for (int z = 0; z < w.setup().deep; ++z) {
        for (int x = 0; x < w.setup().wide; ++x) {
            most = std::max(most, length(w.flow(x, z)));
        }
    }
    return most;
}

void test_still_lake() {
    Dice dice(5);
    ShallowWater lake = water_on({.wide = 60, .deep = 50, .cell = 0.5f, .rub = 0}, [&](int x, int z) {
        const float right = static_cast<float>(x - 25) / 9, down = static_cast<float>(z - 22) / 9;
        return -3 + 4.5f / (1 + right * right + down * down) + between(dice, 0, 0.3f);  // the top of the hill is dry
    });
    lake.fill(0);
    CHECK(lake.depth(25, 22) == 0 && lake.depth(0, 0) > 1);
    float most = 0;
    for (int i = 0; i < 1000; ++i) {
        lake.step(kStep);
        most = std::max(most, fastest(lake));
    }
    std::println("a lake round a hill: at most {} m/s in 1000 steps (limit 1e-6)", most);
    CHECK(most <= 1e-6f);
}

void test_volume() {
    Dice dice(7);
    ShallowWater w = water_on({.wide = 40, .deep = 40, .cell = 0.25f}, [&](int x, int z) { return 0.4f * static_cast<float>((x / 8 + z / 8) % 2) + between(dice, 0, 0.2f) + static_cast<float>(x) * 0.02f; });
    for (int z = 0; z < 40; ++z) {
        for (int x = 20; x < 40; ++x) {
            w.set_depth(x, z, 1.5f);
        }
    }
    const double before = w.volume();
    bool none_below = true, moved = false;
    const int steps = kWatched ? 1000 : 10'000;
    for (int i = 0; i < steps; ++i) {
        if (i % 500 == 0) {  // a flood again and again, or it would soon be a pond
            for (int z = 10; z < 30; ++z) {
                w.push(static_cast<int>(dice.next(40)), z, {between(dice, -8, 8), 0, between(dice, -8, 8)});
            }
            moved = moved || fastest(w) > 1;
        }
        w.step(kStep);
        for (int z = 0; z < 40; ++z) {
            for (int x = 0; x < 40; ++x) {
                none_below = none_below && w.depth(x, z) >= 0;
            }
        }
    }
    std::println("a flood over wet and dry ground: after {} steps {} of its water more or less (limit 1e-6)", steps, std::abs(w.volume() / before - 1));
    CHECK(none_below && moved && std::abs(w.volume() / before - 1) <= 1e-6);
}

// The middle of the times between two moments at which `value` goes up through 0.
struct Swings {
    double last = 0, first_time = -1, last_time = -1;
    int count = 0;
    void take(double time, double value, double step) {
        if (last < 0 && value >= 0) {
            last_time = time - step * value / (value - last);
            first_time = count++ == 0 ? last_time : first_time;
        }
        last = value;
    }
    double period() const { return (last_time - first_time) / (count - 1); }
};

void test_standing_wave() {
    for (const bool along_z : {false, true}) {
        constexpr int kLong = 80;
        constexpr double kLength = 20;
        ShallowWater w = water_on({.wide = along_z ? 3 : kLong, .deep = along_z ? kLong : 3, .cell = 0.25f, .rub = 0}, [](int, int) { return -1.0f; });
        const auto place = [&](int i) { return std::pair{along_z ? 1 : i, along_z ? i : 1}; };
        for (int i = 0; i < kLong; ++i) {
            for (int k = 0; k < 3; ++k) {
                w.set_depth(along_z ? k : i, along_z ? i : k, 1 + 0.01f * static_cast<float>(std::cos(std::numbers::pi * (i + 0.5) / kLong)));
            }
        }
        Swings swings;
        double highest = 0;
        for (int i = 1; i <= 60 * 70; ++i) {
            w.step(kStep);
            const auto [x, z] = place(0);
            swings.take(i * static_cast<double>(kStep), static_cast<double>(w.level(x, z)), static_cast<double>(kStep));
            if (i > 60 * 57) {
                highest = std::max(highest, static_cast<double>(w.level(x, z)));
            }
        }
        const double wanted = 2 * kLength / std::sqrt(kGravity * 1);
        std::println("a standing wave swings in {:.3f} s, on paper {:.3f} s: {:+.2f} % (limit 2); after {} swings {:.0f} % of its height are left", swings.period(), wanted, 100 * (swings.period() / wanted - 1), swings.count, 100 * highest / 0.01);
        CHECK(swings.count >= 4 && std::abs(swings.period() / wanted - 1) < 0.02 && highest > 0.008);
    }
}

// Thacker, 1981: in a bowl shaped like a parabola a flat, leaning surface swings, and its dry edge with it.
void test_bowl() {
    constexpr int kWide = 100;
    constexpr double kCell = 0.1, kEdge = 4, kDeep = 0.5, kShift = 0.5;  // metres: of the edge at rest, in the middle, how far the water swings out
    const auto right = [](int x) { return (x + 0.5 - kWide / 2.0) * kCell; };
    ShallowWater w = water_on({.wide = kWide, .deep = kWide, .cell = static_cast<float>(kCell), .rub = 0}, [&](int x, int z) { return static_cast<float>(kDeep * ((right(x) * right(x) + right(z) * right(z)) / (kEdge * kEdge) - 1)); });
    for (int z = 0; z < kWide; ++z) {
        for (int x = 0; x < kWide; ++x) {
            w.set_depth(x, z, std::max(static_cast<float>(kShift * kDeep / (kEdge * kEdge) * (2 * right(x) - kShift)) - w.ground(x, z), 0.0f));
        }
    }
    const double period = 2 * std::numbers::pi * kEdge / std::sqrt(2 * kGravity * kDeep);
    Swings swings;
    double out = 0;
    for (int i = 1; static_cast<double>(i) * static_cast<double>(kStep) < 4.3 * period; ++i) {
        w.step(kStep);
        double sum = 0, moment = 0;
        for (int z = 0; z < kWide; ++z) {
            for (int x = 0; x < kWide; ++x) {
                sum += static_cast<double>(w.depth(x, z)), moment += static_cast<double>(w.depth(x, z)) * right(x);
            }
        }
        swings.take(i * static_cast<double>(kStep), moment / sum, static_cast<double>(kStep));
        out = static_cast<double>(i) * static_cast<double>(kStep) > 3.3 * period ? std::max(out, moment / sum) : 0;
    }
    std::println("water in a bowl swings in {:.3f} s, on paper {:.3f} s: {:+.2f} % (limit 2); in the fourth swing {:.0f} % as far as in the first", swings.period(), period, 100 * (swings.period() / period - 1), 100 * out / kShift);
    CHECK(swings.count >= 3 && std::abs(swings.period() / period - 1) < 0.02 && out > 0.6 * kShift);
}

void test_dam() {
    constexpr int kLong = 500, kDam = 250;
    constexpr double kCell = 0.1, kHigh = 1, kTime = 3;
    ShallowWater w = water_on({.wide = kLong, .deep = 3, .cell = static_cast<float>(kCell), .rub = 0}, [](int, int) { return 0.0f; });
    for (int x = 0; x < kDam; ++x) {
        for (int z = 0; z < 3; ++z) {
            w.set_depth(x, z, static_cast<float>(kHigh));
        }
    }
    for (int i = 0; i < static_cast<int>(kTime * 60 + 0.5); ++i) {
        w.step(kStep);
    }
    const double speed = std::sqrt(kGravity * kHigh), at_gap = static_cast<double>(w.depth(kDam - 1, 1) + w.depth(kDam, 1)) / 2;
    int front = kDam;
    while (front + 1 < kLong && w.depth(front + 1, 1) > 0.001f) {
        ++front;
    }
    const double ran = (front + 1 - kDam) * kCell / kTime;
    double worst = 0, sum = 0;  // against the whole curve, as part of the height
    for (int x = 0; x < kLong; ++x) {
        const double there = (x + 0.5 - kDam) * kCell / kTime, c = std::clamp((2 * speed - there) / 3, 0.0, speed), off = std::abs(static_cast<double>(w.depth(x, 1)) - c * c / kGravity);
        worst = std::max(worst, off), sum += off / kLong;
    }
    std::println("a broken dam: {:.4f} m deep at the gap, on paper {:.4f}: {:+.1f} % (limit 5); the front, 1 mm thin, runs {:.2f} m/s, on paper {:.2f}: {:+.1f} % (limit 20); off the curve by {:.3f} m at most, {:.4f} in the mean", at_gap, 4 * kHigh / 9, 100 * (at_gap / (4 * kHigh / 9) - 1), ran, 2 * speed, 100 * (ran / (2 * speed) - 1), worst, sum);
    CHECK(std::abs(at_gap / (4 * kHigh / 9) - 1) < 0.05 && std::abs(ran / (2 * speed) - 1) < 0.2 && worst < 0.05);
}

// Into water that is there already a step runs ahead (Stoker, 1957). How fast, follows from the push of the water alone: whoever loses some gets it wrong.
void test_dam_on_wet() {
    constexpr int kLong = 500, kDam = 250;
    constexpr double kCell = 0.1, kHigh = 1, kLow = 0.1, kTime = 3;
    double low = kLow, high = kHigh;  // the depth behind the step, where both sides of the sum meet
    for (int i = 0; i < 100; ++i) {
        const double middle = (low + high) / 2, step = (middle - kLow) * std::sqrt(kGravity / 2 * (1 / middle + 1 / kLow)), fan = 2 * (std::sqrt(kGravity * kHigh) - std::sqrt(kGravity * middle));
        (step < fan ? low : high) = middle;
    }
    const double behind = low, wanted = behind * 2 * (std::sqrt(kGravity * kHigh) - std::sqrt(kGravity * behind)) / (behind - kLow);
    ShallowWater w = water_on({.wide = kLong, .deep = 3, .cell = static_cast<float>(kCell), .rub = 0}, [](int, int) { return 0.0f; });
    for (int x = 0; x < kLong; ++x) {
        for (int z = 0; z < 3; ++z) {
            w.set_depth(x, z, static_cast<float>(x < kDam ? kHigh : kLow));
        }
    }
    for (int i = 0; i < static_cast<int>(kTime * 60 + 0.5); ++i) {
        w.step(kStep);
    }
    int front = kLong - 1;
    while (static_cast<double>(w.depth(front, 1)) < (behind + kLow) / 2) {
        --front;
    }
    const double ran = (front + 1 - kDam) * kCell / kTime, deep = static_cast<double>(w.depth(front - 20, 1));
    std::println("the same on shallow water: a step of {:.4f} m, on paper {:.4f} ({:+.1f} %, limit 3), runs {:.2f} m/s, on paper {:.2f} ({:+.1f} %, limit 3)", deep, behind, 100 * (deep / behind - 1), ran, wanted, 100 * (ran / wanted - 1));
    CHECK(std::abs(deep / behind - 1) < 0.03 && std::abs(ran / wanted - 1) < 0.03);
}

BodyId put(World& world, Vec3 half, Place at, float density, Quat turn = {}) {
    Setup s;
    s.solid = {.half = half}, s.where = {at, turn}, s.density = density;
    return world.add(s);
}

void test_raft() {
    ShallowWater w = water_on({.corner = {-4, 0, -4}, .wide = 32, .deep = 32, .cell = 0.25f, .rub = 0.05f}, [](int, int) { return -2.0f; });
    w.fill(0);
    World world;
    const BodyId raft = put(world, {1.5f, 0.2f, 1}, {0.07, 0.1, 0.03}, 400);
    bool awake = true;  // kept so at first: it may fall asleep while it still rises or sinks by a few millimetres
    const auto run = [&](float seconds) {
        for (int i = 0; i < static_cast<int>(seconds / kStep); ++i) {
            if (awake) {
                world.wake(raft);
            }
            w.act(world, kStep), world.step(kStep), w.step(kStep);
        }
    };
    run(60);
    double outside = 0, count = 0, under_it = 0, covered = 0;
    for (int i = 0; i < 300; ++i) {  // what is left of the waves does not count
        run(kStep * 1.5f);
        for (int z = 0; z < 32; ++z) {
            for (int x = 0; x < 32; ++x) {
                const bool far = std::abs(x - 15.5) > 8 || std::abs(z - 15.5) > 6, near = std::abs(x - 15.5) < 4 && std::abs(z - 15.5) < 2;
                outside += far ? static_cast<double>(w.level(x, z)) : 0, count += far;
                under_it += near ? static_cast<double>(w.level(x, z)) : 0, covered += near;
            }
        }
    }
    const double mass = static_cast<double>(world.mass(raft)), wanted = mass / 1000 / 64, lifted = outside / count, deep = lifted - (world.where(raft).at.y - 0.2);
    std::println("a raft of {:.0f} kg lifts the water by {:.3f} mm, its weight says {:.3f} ({:+.2f} %, limit 2); under it {:.3f}; it lies {:.2f} cm deep, its weight says {:.2f}", mass, 1000 * lifted, 1000 * wanted, 100 * (lifted / wanted - 1), 1000 * under_it / covered, 100 * deep, mass / 60);
    CHECK(std::abs(lifted / wanted - 1) < 0.02 && std::abs(under_it / covered - lifted) < 0.0005 && std::abs(deep - mass / 6000) < 0.002);
    CHECK(std::abs(world.where(raft).at.x - 0.07) < 0.1 && std::abs(world.where(raft).at.z - 0.03) < 0.1);
    awake = false, run(5);
    CHECK(world.asleep(raft));
    // A wave comes, and it wakes and bobs.
    for (int z = 0; z < 32; ++z) {
        w.set_depth(0, z, 2.6f), w.set_depth(1, z, 2.6f);
    }
    double low = 1, high = -1;
    for (int i = 0; i < 180; ++i) {
        run(kStep * 1.5f);
        low = std::min(low, world.where(raft).at.y), high = std::max(high, world.where(raft).at.y);
    }
    std::println("a wave lifts and lowers it by {:.1f} cm", 100 * (high - low));
    CHECK(high - low > 0.02 && high - low < 0.6);
}

// Two lakes: on one a raft is a box, on the other the hull of the same eight corners. Thrown in askew and pushed, they go the same way, and so does the water.
void test_hull_as_box() {
    const Vec3 half{1.5f, 0.3f, 1};
    std::vector<Vec3> corners;
    for (int i = 0; i < 8; ++i) {
        corners.push_back({i % 2 == 0 ? -half.x : half.x, i / 2 % 2 == 0 ? -half.y : half.y, i / 4 == 0 ? -half.z : half.z});
    }
    const auto hull = std::make_shared<const Hull>(corners);
    std::array<ShallowWater, 2> water{water_on({.corner = {-4, 0, -4}, .wide = 32, .deep = 32, .cell = 0.25f}, [](int, int) { return -2.0f; }), water_on({.corner = {-4, 0, -4}, .wide = 32, .deep = 32, .cell = 0.25f}, [](int, int) { return -2.0f; })};
    std::array<World, 2> world;
    std::array<BodyId, 2> raft;
    const Quat leans = turn_about({0, 0, 1}, 0.2f);
    for (const std::size_t k : {0U, 1U}) {
        water[k].fill(0);
        Setup s{.solid = {.half = half}, .where = {{0.1, 0.3, 0.05}, leans}, .velocity = {1.5f, 0, 0.5f}, .density = 400};
        if (k == 1) {
            s.hull = hull, s.where.turn = leans * back(hull->lies().turn);
        }
        raft[k] = world[k].add(s);
    }
    double apart = 0, levels = 0, most = 0;
    float askew = 0;
    for (int i = 0; i < 240; ++i) {
        for (const std::size_t k : {0U, 1U}) {
            water[k].act(world[k], kStep), world[k].step(kStep), water[k].step(kStep);
        }
        const Transform &a = world[0].where(raft[0]), &b = world[1].where(raft[1]);
        apart = std::max(apart, static_cast<double>(length(b.at - a.at)));
        for (const Vec3 axis : {Vec3{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}) {
            askew = std::max(askew, length(turned(a.turn, axis) - turned(b.turn * hull->lies().turn, axis)));
        }
        for (int z = 0; z < 32; ++z) {
            for (int x = 0; x < 32; ++x) {
                levels = std::max(levels, static_cast<double>(std::abs(water[0].level(x, z) - water[1].level(x, z))));
                most = std::max(most, static_cast<double>(std::abs(water[0].level(x, z))));
            }
        }
    }
    std::println("a raft as a box and as a hull: {:.2g} m apart after 4 s, turned apart by {:.2g}, and the water of waves up to {:.1f} cm differs by {:.2g} m", apart, askew, 100 * most, levels);
    CHECK(apart < 0.005 && askew < 0.005f && levels < 0.002 && most > 0.05);
}

// Rafts side by side in the draught of a broken dam are thrown about, but none stands on its edge or sinks.
void test_rafts_in_a_flood() {
    ShallowWater w = water_on({.corner = {}, .wide = 128, .deep = 64, .cell = 0.1f}, [](int x, int z) { return x == 50 && (z < 20 || z > 44) ? 3.0f : 0.0f; });
    for (int z = 0; z < 64; ++z) {
        for (int x = 0; x < 50; ++x) {
            w.set_depth(x, z, 1.5f);
        }
    }
    World world;
    Setup floor;
    floor.solid = {.half = {20, 0.5f, 20}}, floor.where = {{6, -0.5, 3}, {}}, floor.density = 0;
    world.add(floor);
    for (const auto& [from, to] : {std::pair{0.0, 2.0}, std::pair{4.5, 6.4}}) {  // what is left of the dam
        Setup wall;
        wall.solid = {.half = {0.05f, 1.5f, static_cast<float>(to - from) / 2}}, wall.where = {{5.05, 1.5, (from + to) / 2}, {}}, wall.density = 0;
        world.add(wall);
    }
    std::vector<BodyId> rafts;
    for (int i = 0; i < 6; ++i) {
        rafts.push_back(put(world, {0.5f, 0.15f, 0.35f}, {1.2 + i % 2 * 1.5, 1.55, 1.9 + (i / 2) * 1.3}, 400));
    }
    float leans = 1;
    double deepest = 0;  // below the surface, of the middle of a raft, once the waves that wash over them are past
    for (int i = 0; i < 900; ++i) {
        w.act(world, kStep), world.step(kStep), w.step(kStep);
        for (const BodyId raft : rafts) {
            leans = std::min(leans, turned(world.where(raft).turn, {0, 1, 0}).y);
            const int x = std::clamp(static_cast<int>(world.where(raft).at.x * 10), 0, 127), z = std::clamp(static_cast<int>(world.where(raft).at.z * 10), 0, 63);
            deepest = i < 600 ? 0 : std::max(deepest, static_cast<double>(w.level(x, z)) - world.where(raft).at.y);
        }
    }
    std::println("six rafts behind a broken dam lean by {:.0f} degrees at most (limit 60), and after 10 s their middle is {:.2f} m under water at most (limit 0.15)", std::acos(leans) * 180 / std::numbers::pi_v<float>, deepest);
    CHECK(leans > 0.5f && deepest < 0.15);
}

// A raft that is thrown along takes the water under it with it, and all that it loses the water gets.
void test_raft_pushes_water() {
    ShallowWater w = water_on({.corner = {-10, 0, -4}, .wide = 80, .deep = 32, .cell = 0.25f, .rub = 0}, [](int, int) { return -1.0f; });
    w.fill(0);
    World world;
    Setup s;
    s.solid = {.half = {1, 0.2f, 1}}, s.where = {{-5, 0, 0}, {}}, s.velocity = {3, 0, 0};
    const BodyId raft = world.add(s);
    for (int i = 0; i < 40; ++i) {
        w.act(world, kStep), world.step(kStep), w.step(kStep);
    }
    double flows = 0;
    for (int z = 0; z < 32; ++z) {
        for (int x = 0; x < 80; ++x) {
            flows += static_cast<double>(w.flow(x, z).x * w.depth(x, z)) * 62.5;
        }
    }
    const double lost = static_cast<double>(world.mass(raft)) * (3 - static_cast<double>(world.velocity(raft).x));
    std::println("a raft that was thrown along lost {:.0f} kg m/s, and the water has {:.0f} ({:+.2f} %, limit 2)", lost, flows, 100 * (flows / lost - 1));
    CHECK(world.velocity(raft).x < 2.5f && std::abs(flows / lost - 1) < 0.02);
}

std::uint64_t hash(std::uint64_t so_far, auto value) { return (so_far ^ static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(value))) * 1099511628211U; }
std::uint64_t hash_of(const ShallowWater& w) {
    std::uint64_t all = 14695981039346656037U;
    for (int z = 0; z < w.setup().deep; ++z) {
        for (int x = 0; x < w.setup().wide; ++x) {
            const Vec3 f = w.flow(x, z);
            all = hash(hash(hash(all, w.depth(x, z)), f.x), f.z);
        }
    }
    return all;
}
struct Ended {
    std::uint64_t water, bodies;
    friend bool operator==(const Ended&, const Ended&) = default;
};
Ended flood(Jobs* jobs, bool with_bodies, int steps) {
    Dice dice(3);
    ShallowWater w = water_on({.corner = {-10, 0, -10}, .wide = 80, .deep = 75, .cell = 0.25f}, [&](int x, int) { return between(dice, 0, 0.1f) - static_cast<float>(x) * 0.01f; });
    for (int z = 0; z < 75; ++z) {
        for (int x = 0; x < 30; ++x) {
            w.set_depth(x, z, 2);
        }
    }
    World world;
    std::vector<BodyId> crates;
    for (int i = 0; with_bodies && i < 20; ++i) {
        crates.push_back(put(world, {0.3f, 0.2f, 0.4f}, {-9 + 0.9 * (i % 5), 2.2 + i / 5, -5 + 2.0 * (i % 7)}, 300 + 30 * static_cast<float>(i)));
    }
    for (int i = 0; i < steps; ++i) {
        w.act(world, kStep), world.step(kStep, jobs), w.step(kStep, jobs);
    }
    std::uint64_t bodies = 1;
    for (const BodyId id : crates) {
        const Transform& t = world.where(id);
        bodies = hash(hash(hash(hash(bodies, static_cast<float>(t.at.x)), static_cast<float>(t.at.y)), static_cast<float>(t.at.z)), t.turn.w);
    }
    return {hash_of(w), bodies};
}
void test_same_everywhere() {
    const int steps = kWatched ? 60 : 300;
    const Ended alone = flood(nullptr, true, steps);
    for (const unsigned threads : {1U, 3U, 8U, 16U}) {
        Jobs jobs(threads);
        CHECK(flood(&jobs, true, steps) == alone);
    }
    // Written down from one computer. Who gets another number has a compiler or a processor that reckons otherwise.
    const std::uint64_t water = flood(nullptr, false, 60).water;
    std::println("the same flood with 1, 3, 8 and 16 threads; without bodies it is {:#x} after a second", water);
    CHECK(water == 0xcc32fdfdf5f9f9a4U);
}

void test_refuses() {
    const std::vector<float> flat(4);
    CHECK(throws<std::invalid_argument>([&] { ShallowWater({.wide = 2, .deep = 3}, flat); }));
    CHECK(throws<std::invalid_argument>([&] { ShallowWater({.wide = 2, .deep = 2, .cell = 0}, flat); }));
    CHECK(throws<std::invalid_argument>([&] { ShallowWater({.wide = 2, .deep = 2}, std::vector<float>{0, 0, 0, NAN}); }));
    ShallowWater w({.wide = 2, .deep = 2}, flat);
    CHECK(throws<std::invalid_argument>([&] { w.set_depth(0, 0, 500); }));
}

void bench() {
    for (const int edge : {128, 256}) {
        for (const unsigned threads : {1U, 8U}) {
            Jobs jobs(threads);
            Dice dice(3);
            const double half = edge * 0.125;
            ShallowWater w = water_on({.corner = {-half, 0, -half}, .wide = edge, .deep = edge, .cell = 0.25f}, [&](int, int) { return between(dice, -1, -0.8f); });
            w.fill(0);
            World world;
            for (int i = 0; i < 20; ++i) {
                put(world, {0.5f, 0.2f, 0.7f}, {1.8 * (i % 5) - 4, 0.3, 2.0 * (i / 5) - 4}, 500);
            }
            std::vector<double> act, step;
            for (int i = 0; i < 600; ++i) {
                const auto now = [] { return std::chrono::steady_clock::now(); };
                const auto ms = [](auto from, auto to) { return std::chrono::duration<double, std::milli>(to - from).count(); };
                const auto a = now();
                w.act(world, kStep);
                const auto b = now();
                world.step(kStep);
                const auto c = now();
                w.step(kStep, &jobs);
                act.push_back(ms(a, b)), step.push_back(ms(c, now()));
            }
            std::ranges::sort(act), std::ranges::sort(step);
            std::println("{0} x {0} columns, {1} threads: a step {2:.3f} ms (the fastest {3:.3f}), in {4} parts; 20 rafts {5:.3f} ms", edge, threads, step[300], step[0], w.parts(), act[300]);
        }
    }
}

}  // namespace

int main(int count, char** words) {
    if (count > 1 && std::string_view(words[1]) == "bench") {
        bench();
        return 0;
    }
    test_still_lake();
    test_volume();
    test_standing_wave();
    test_bowl();
    test_dam();
    test_dam_on_wet();
    test_raft();
    test_hull_as_box();
    test_rafts_in_a_flood();
    test_raft_pushes_water();
    test_refuses();
    test_same_everywhere();
}

// Things break where and when the formulas for beams and pillars say, and what falls off goes on as it should.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <print>
#include <stdexcept>
#include <vector>

#include "engine/rigid/breaking/breakable.hpp"
#include "engine/tests/check.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60, kGravity = 9.81f;
const Place kFar{300'000, 60, -200'000};

void floor_under(World& world, Place at) { world.add({.solid = {.half = {50, 1, 50}}, .where = {at + Vec3{0, -1, 0}, {}}, .density = 0}); }
void run(World& world, Breakable& it, float seconds) {
    for (int i = 0; i < static_cast<int>(seconds * 60 + 0.5f); ++i) {
        world.step(kStep), it.act(world);
    }
}

// The forces in a beam that sticks out, in pieces, against those in a whole one.
void test_beam_forces() {
    constexpr float kEach = 0.1f, kWide = 0.05f, kHigh = 0.12f, kDensity = 600;
    for (const int many : {4, 30}) {
        std::vector<Vec3> pieces;
        std::vector<std::uint8_t> held;
        std::vector<Seam> seams;
        std::vector<Load> loads;
        for (int i = 0; i <= many; ++i) {
            const float x = static_cast<float>(i) * kEach;
            pieces.push_back({x - kEach / 2, 0, 0}), held.push_back(i == 0), loads.push_back({{0, -kGravity * kDensity * kEach * kWide * kHigh, 0}, {}});
            if (i > 0) {
                seams.push_back({static_cast<std::uint32_t>(i - 1), static_cast<std::uint32_t>(i), {x - kEach, 0, 0}, {0, 0, kWide / 2}, {0, kHigh / 2, 0}});
            }
        }
        Stress stress(pieces, held, seams);
        const int rounds = stress.balance(loads, 1e-4f);
        for (int i = 0; i < many; ++i) {
            const float rest = static_cast<float>(many - i) * kEach, bends = kGravity * kDensity * kHigh * kWide * rest * rest / 2 / (kWide * kHigh * kHigh / 6), shears = 1.5f * kGravity * kDensity * rest;
            const Strain got = stress.strain(static_cast<std::size_t>(i));
            CHECK(std::abs(got.pull / bends - 1) < 0.01f && std::abs(got.press / bends - 1) < 0.01f && std::abs(got.shear / shears - 1) < 0.01f);
        }
        std::println("a beam in {} pieces: every seam bears what the formula says to 1 in 100, after {} rounds", many, rounds);
    }
    // Held at both ends it is not enough to look at what hangs on a seam: at its ends w l^2 / 12, in the middle half of that.
    constexpr int kMany = 40;
    std::vector<Vec3> pieces;
    std::vector<std::uint8_t> held;
    std::vector<Seam> seams;
    std::vector<Load> loads;
    for (int i = 0; i <= kMany + 1; ++i) {
        const float x = static_cast<float>(i) * kEach;
        pieces.push_back({x - kEach / 2, 0, 0}), held.push_back(i == 0 || i == kMany + 1), loads.push_back({{0, -100, 0}, {}});
        if (i > 0) {
            seams.push_back({static_cast<std::uint32_t>(i - 1), static_cast<std::uint32_t>(i), {x - kEach, 0, 0}, {0, 0, kWide / 2}, {0, kHigh / 2, 0}});
        }
    }
    Stress stress(pieces, held, seams);
    stress.balance(loads, 1e-4f, 2000);
    const float w = 100 / kEach, l = kMany * kEach, stands = kWide * kHigh * kHigh / 6, ends = w * l * l / 12 / stands, middle = w * l * l / 24 / stands;
    std::println("held at both ends: {:.2f} and {:.2f} MPa at its end and middle, by the formula {:.2f} and {:.2f}", stress.strain(0).pull / 1e6f, stress.strain(kMany / 2).pull / 1e6f, ends / 1e6f, middle / 1e6f);
    CHECK(std::abs(stress.strain(0).pull / ends - 1) < 0.03f && std::abs(stress.strain(kMany / 2).pull / middle - 1) < 0.03f);
    CHECK(throws<std::invalid_argument>([] { Stress({{}, {1, 0, 0}}, {}, {{0, 1, {}, {}, {0, 1, 0}}}); }) && throws<std::invalid_argument>([] { Stress({{}}, {}, {{0, 1, {}, {1, 0, 0}, {0, 1, 0}}}); }));
}

BreakPlan shelf(float length, float bears) {
    BreakPlan plan;
    add_beam(plan, {-0.2f, 0, 0}, {length, 0, 0}, {0, 1, 0}, 0.2f, 0.04f, static_cast<int>(length / 0.2f + 0.5f) + 1, {bears, bears * 5, bears}, 600);
    plan.parts[0].held = true;
    return plan;
}

// A plank that sticks out of a wall snaps at the wall as soon as it is longer than strength and weight allow: pull = 3 density g length^2 / height.
void test_plank() {
    const float longest = 3, bears = 3 * 600 * kGravity * longest * longest / 0.04f;
    for (const float length : {2.8f, 3.2f}) {
        World world;
        floor_under(world, kFar + Vec3{0, -2, 0});
        Breakable plank(world, shelf(length, bears), {kFar, turn_about({0, 1, 0}, 0.6f)});
        world.step(kStep), plank.act(world);
        const float strained = plank.clumps() == 1 ? plank.strained(0) : 0;
        run(world, plank, 5);
        std::println("a plank of {} m that may be {} m long: its first seam bears {:.2f} of what it can, {} of {} open", length, longest, strained, plank.open_seams(), plank.plan().seams.size());
        CHECK(length < longest ? plank.open_seams() == 0 && std::abs(strained - length * length / (longest * longest)) < 0.01f : plank.open_seams() >= 1);
        CHECK(length < longest || (world.where(plank.body(1)).at.y < kFar.y - 1.9 && world.mass(plank.body(0)) == 0));
    }
    // One that is short enough, until something is put on its end: pull = 6 m g length / (wide height^2) more.
    for (const float more : {0.9f, 1.1f}) {
        World world;
        Breakable plank(world, shelf(2, bears), {kFar, {}});
        const float left = bears * (1 - 4.0f / 9), mass = left * 0.2f * 0.04f * 0.04f / (6 * kGravity * 1.9f) * more, half = 0.1f;
        const BodyId crate = world.add({.solid = {.half = {half, half, half}}, .where = {kFar + Vec3{1.9f, 0.02f + half, 0}, {}}, .density = mass / (8 * half * half * half)});
        run(world, plank, 1.5f);
        std::println("{:.1f} kg on its end, {} of what it bears: {} seams open", mass, more, plank.open_seams());
        CHECK(more < 1 ? plank.open_seams() == 0 && std::abs(world.where(crate).at.y - kFar.y - 0.12) < 0.01 : plank.open_seams() == 1 && world.where(crate).at.y < kFar.y - 3);
        CHECK(more < 1 || plank.clumps() == 2);
    }
}

// A pillar of bricks bears itself up to strength / (density g), and then its foot is crushed.
void test_pillar() {
    for (const int bricks : {10, 12}) {  // the lowest is held, so its seam bears one less
        BreakPlan plan;
        for (int i = 0; i < bricks; ++i) {
            plan.parts.push_back({.solid = {.half = {0.25f, 0.25f, 0.25f}}, .at = {{0, static_cast<float>(i) * 0.5f, 0}, {}}, .density = 2000, .held = i == 0});
        }
        join_flush(plan, {1e5f, 10 * 0.5f * 2000 * kGravity, 1e5f});
        CHECK(plan.seams.size() == static_cast<std::size_t>(bricks) - 1 && std::abs(length(plan.seams[0].seam.wide) - 0.25f) < 1e-5f);
        World world;
        Breakable pillar(world, plan, {kFar, {}});
        run(world, pillar, 0.5f);
        CHECK((pillar.open_seams() == 0) == (bricks == 10));
    }
}

// Four legs under a heavy top. Without one of them it is held by three; without two on the same side it bends over and falls that way.
void test_legs() {
    BreakPlan plan;
    plan.parts.push_back({.solid = {.half = {1.2f, 0.5f, 1.2f}}, .at = {{0, 4.5f, 0}, {}}, .density = 400});
    for (const auto& [x, z] : {std::array{-1.0f, -1.0f}, {1.0f, -1.0f}, {-1.0f, 1.0f}, {1.0f, 1.0f}}) {
        const auto leg = add_beam(plan, {x, 0, z}, {x, 4, z}, {0, 0, 1}, 0.24f, 0.24f, 4, wood_joint, 600);
        plan.parts[leg[0]].held = true;
        plan.seams.push_back({{leg.back(), 0, {x, 4, z}, {0.12f, 0, 0}, {0, 0, 0.12f}}, wood_joint});
    }
    World world;
    floor_under(world, kFar);
    Breakable tower(world, plan, {kFar, {}});
    run(world, tower, 1);
    CHECK(tower.open_seams() == 0 && tower.clumps() == 1 && world.mass(tower.body(0)) == 0);
    // Between two seams the saw cuts the leg itself in two.
    CHECK(tower.cut(world, kFar + Vec3{1, 1.6f, 1}, {0, 1, 0}, 0.3f) == 1 && tower.parts() == 18);
    run(world, tower, 1);
    CHECK(tower.clumps() == 2 && world.where(tower.body(0)).at.y > kFar.y + 4.49);  // the stump is for itself now
    // Exactly at a seam it opens that, and cuts no sliver off. The top still stands on what is below the cuts.
    CHECK(tower.cut(world, kFar + Vec3{1, 2, -1}, {0, 1, 0}, 0.3f) == 1 && tower.parts() == 18 && tower.open_seams() == 1);
    run(world, tower, 0.1f);
    CHECK(tower.clumps() > 3 && world.mass(tower.body(0)) > 1000);
    run(world, tower, 3);
    CHECK(world.where(tower.body(0)).at.y > kFar.y + 4.4);
    // A notch of half a metre in both, and it falls to that side.
    CHECK(tower.cut(world, kFar + Vec3{1, 2.5f, 0}, {0, 1, 0}, 1.05f, 0.5f) == 2);
    run(world, tower, 10);
    const Vec3 top = world.where(tower.body(0)).at - kFar;
    std::println("without its two eastern legs the tower lies {:.1f} m to the east, {:.1f} high, in {} bodies", top.x, top.y, tower.clumps());
    CHECK(top.x > 1.5f && top.y < 1.5f && std::abs(top.z) < 1 && world.awake() == 0);
    const std::size_t before = tower.clumps();
    CHECK(world.alive(tower.body(0)));
    tower.take_out(world, 0);
    CHECK(!world.alive(tower.body(0)) && tower.clumps() == before - 1);
    run(world, tower, 1);
}

// A ball that goes through a thin wall gives it what it loses itself, and what flew as one goes on turning about the same middle.
void test_momentum() {
    World world({.gravity = {}});
    BreakPlan plan;
    for (int i = 0; i < 25; ++i) {
        plan.parts.push_back({.solid = {.half = {0.1f, 0.1f, 0.05f}}, .at = {{static_cast<float>(i % 5) * 0.2f - 0.4f, static_cast<float>(i / 5) * 0.2f, 0}, {}}, .density = 1800, .held = i < 5});
    }
    join_flush(plan, mortar);
    CHECK(plan.seams.size() == 40);
    Breakable wall(world, plan, {kFar, {}});
    const float r = 0.12f, mass = 100;
    const BodyId ball = world.add({.solid = {.shape = Shape::ball, .half = {r, r, r}}, .where = {kFar + Vec3{0, 0.62f, 2}, {}}, .velocity = {0, 0, -20}, .density = mass / volume({.shape = Shape::ball, .half = {r, r, r}})});
    run(world, wall, 1);
    float flies = 0;
    for (std::size_t i = 0; i < wall.parts(); ++i) {
        flies += world.mass(wall.body(i)) > 0 ? -world.velocity(wall.body(i)).z * 1800 * 0.2f * 0.2f * 0.1f : 0;
    }
    const float left = -world.velocity(ball).z * mass;
    std::println("a ball of 2000 Ns knocks {} seams of a wall open and flies on with {:.0f}; the bricks took {:.0f}, the ground the rest", wall.open_seams(), left, flies);
    CHECK(wall.open_seams() > 3 && wall.clumps() > 1 && left > 600 && left + flies < 2020 && left + flies > 1500);

    // A long beam that spins in empty space: cut in the middle, its halves share its speed, its momentum and its spin.
    BreakPlan beam;
    add_beam(beam, {-2, 0, 0}, {2, 0, 0}, {0, 1, 0}, 0.1f, 0.1f, 8, {1e9f, 1e9f, 1e9f});
    Breakable flying(world, beam, {kFar + Vec3{0, 50, 0}, {}});
    const BodyId whole = world.whole(flying.body(0));
    world.push_and_turn(whole, {40, 0, 0}, {0, 0, 80});
    run(world, flying, 0.5f);
    const Vec3 spin = world.spin(whole), velocity = world.velocity(whole);
    const Place middle = world.where(whole).at;
    const Vec3 along = turned(world.where(flying.body(0)).turn, {1, 0, 0});
    CHECK(flying.clumps() == 1 && flying.cut(world, middle, along, 0.2f) == 1);
    run(world, flying, kStep);
    CHECK(flying.clumps() == 2);
    Vec3 all, turning;
    for (const std::size_t part : {std::size_t{0}, std::size_t{7}}) {
        const BodyId half = world.whole(flying.body(part));
        const Vec3 v = world.velocity(half);
        CHECK(length(world.spin(half) - spin) < 1e-3f * length(spin));
        all = all + v * world.mass(half), turning = turning + cross(world.where(half).at - (middle + velocity * kStep), v * world.mass(half)) + world.angular_momentum(half);
    }
    CHECK(length(all - Vec3{40, 0, 0}) < 0.1f && length(turning - Vec3{0, 0, 80}) < 0.5f);
}

// All that moves and all that could still fall, in joules.
double energy_of(const World& world, const Breakable& it, Place ground) {
    double all = 0;
    for (std::size_t i = 0; i < it.parts(); ++i) {
        const BodyId id = it.body(i);
        const Vec3 half = it.plan().parts[i].solid.half, square{half.x * half.x, half.y * half.y, half.z * half.z};
        const Vec3 v = world.velocity(id), w = turned(back(world.where(id).turn), world.spin(id));
        const float mass = 8 * half.x * half.y * half.z * it.plan().parts[i].density;
        const float spins = (square.y + square.z) * w.x * w.x + (square.x + square.z) * w.y * w.y + (square.x + square.y) * w.z * w.z;
        all += static_cast<double>(mass * (dot(v, v) / 2 + spins / 6 + kGravity * (world.where(id).at - ground).y));
    }
    return all;
}

// A scaffold of three floors comes down because two of its legs lose a piece. Whatever breaks on the way, and whatever lies on what: it never has more
// energy than before, or its boards would fly higher than they ever were.
void test_energy() {
    World world;
    floor_under(world, kFar);
    BreakPlan plan;
    constexpr Strength kBoards{8e5f, 1e7f, 8e5f};
    for (int i = 0; i < 4; ++i) {
        const float x = i % 2 == 0 ? -1.0f : 1.0f, z = i < 2 ? -1.0f : 1.0f;
        plan.parts[add_beam(plan, {x, 0, z}, {x, 6, z}, {0, 0, 1}, 0.16f, 0.16f, 12, wood_joint)[0]].held = true;
    }
    for (const float y : {1.75f, 3.75f, 5.75f}) {
        for (const float side : {-1.0f, 1.0f}) {
            add_beam(plan, {-0.92f, y, side}, {0.92f, y, side}, {0, 1, 0}, 0.1f, 0.16f, 4, wood_joint);
        }
        for (int i = 0; i < 9; ++i) {
            const float x = 0.2f * static_cast<float>(i) - 0.8f;
            add_beam(plan, {x, y + 0.1f, -1.2f}, {x, y + 0.1f, 1.2f}, {0, 1, 0}, 0.19f, 0.04f, 5, wood_joint);
        }
    }
    join_flush(plan, kBoards);
    Breakable scaffold(world, plan, {kFar, {}});
    run(world, scaffold, 0.5f);
    CHECK(scaffold.open_seams() == 0);
    CHECK(scaffold.cut(world, kFar + Vec3{1, 0.9f, 0}, {0, 1, 0}, 1.1f, 0.6f) >= 2);
    const double begin = energy_of(world, scaffold, kFar);
    double before = begin, most = 0;
    for (int i = 0; i < 300; ++i) {
        run(world, scaffold, kStep);
        const double now = energy_of(world, scaffold, kFar);
        most = std::max(most, now - before), before = std::min(before, now);
    }
    std::println("a scaffold of {} parts falls into {} bodies: of {:.0f} J it has {:.0f} left, and never got back more than {:.0f}", scaffold.parts(), scaffold.clumps(), begin, before, most);
    CHECK(scaffold.clumps() > 5 && most < 0.003 * begin && before < 0.4 * begin);
}

// What a beam has joined already gets no second seam, or it would be twice as strong as it says.
void test_joined_once() {
    BreakPlan plan;
    add_beam(plan, {-1, 0, 0}, {1, 0, 0}, {0, 1, 0}, 0.1f, 0.1f, 5, wood_joint);
    add_beam(plan, {-1, 0.1f, 0}, {1, 0.1f, 0}, {0, 1, 0}, 0.1f, 0.1f, 5, wood_joint);
    join_flush(plan, wood_joint);
    CHECK(plan.seams.size() == 4 + 4 + 5);
    join_flush(plan, wood_joint);
    CHECK(plan.seams.size() == 13);
}

struct Dropped {
    std::size_t seams, open, bodies, awake;
};
Dropped drop_pallet(float high) {
    World world;
    floor_under(world, kFar);
    BreakPlan plan;  // a pallet: three beams and five planks across
    std::vector<std::vector<std::uint32_t>> beams;
    for (int i = 0; i < 3; ++i) {
        beams.push_back(add_beam(plan, {-1, 0.05f, static_cast<float>(i) - 1}, {1, 0.05f, static_cast<float>(i) - 1}, {0, 1, 0}, 0.1f, 0.1f, 5, wood_joint));
    }
    for (int i = 0; i < 5; ++i) {
        add_beam(plan, {static_cast<float>(i) * 0.4f - 0.8f, 0.115f, -1.05f}, {static_cast<float>(i) * 0.4f - 0.8f, 0.115f, 1.05f}, {0, 1, 0}, 0.2f, 0.03f, 5, wood_joint);
    }
    const std::size_t beams_only = plan.seams.size();
    join_flush(plan, {1e6f, 1e7f, 1e6f});
    CHECK(plan.seams.size() > beams_only + 14);
    Breakable pallet(world, plan, {kFar + Vec3{0, high, 0}, turn_about(unit(Vec3{1, 0.3f, 0.5f}), high > 1 ? 0.5f : 0)});
    run(world, pallet, 8);
    return {pallet.plan().seams.size(), pallet.open_seams(), pallet.clumps(), world.awake()};
}

// The faster it hits the ground the more of it breaks; put down gently it stays whole.
void test_falls() {
    std::size_t before = 0;
    for (const float high : {0.02f, 3.0f, 15.0f}) {
        const Dropped is = drop_pallet(high);
        std::println("a pallet from {} m: {} of {} seams open, {} bodies", high, is.open, is.seams, is.bodies);
        CHECK(high > 1 ? is.open > before : is.open == 0);
        CHECK(is.awake == 0);
        before = is.open;
    }
}

// Its planks come to lie on each other in another way from each height, and in each of them they come to rest.
void test_pieces_sleep() {
    int restless = 0;
    for (int i = 0; i < 40; ++i) {
        const float high = 3 + 0.35f * static_cast<float>(i);
        if (const Dropped is = drop_pallet(high); is.awake > 0) {
            std::println("a pallet from {} m: {} of {} bodies are awake after eight seconds", high, is.awake, is.bodies);
            ++restless;
        }
    }
    CHECK(restless == 0);
}

void test_same_on_threads() {
    std::vector<Place> first;
    for (const unsigned threads : {1u, 8u}) {
        World world;
        floor_under(world, kFar);
        BreakPlan plan;
        for (int i = 0; i < 6 * 6 * 12; ++i) {
            const int x = i % 6, z = i / 6 % 6, y = i / 36;
            if (x == 0 || x == 5 || z == 0 || z == 5) {
                plan.parts.push_back({.solid = {.half = {0.25f, 0.25f, 0.25f}}, .at = {Vec3{static_cast<float>(x), static_cast<float>(y) + 0.5f, static_cast<float>(z)} * 0.5f, {}}, .density = 1800, .held = y == 0});
            }
        }
        join_flush(plan, mortar);
        Breakable tower(world, plan, {kFar, {}});
        Jobs jobs(threads);
        const float r = 0.4f;
        world.add({.solid = {.shape = Shape::ball, .half = {r, r, r}}, .where = {kFar + Vec3{1.2f, 2, 12}, {}}, .velocity = {0, 2, -25}, .density = 7000});
        for (int i = 0; i < 300; ++i) {
            world.step(kStep, &jobs), tower.act(world);
        }
        std::vector<Place> now;
        for (std::size_t i = 0; i < tower.parts(); ++i) {
            now.push_back(world.where(tower.body(i)).at);
        }
        std::println("a tower of {} bricks, hit by 1.9 t of steel: {} of {} seams open, {} bodies, on {} threads", tower.parts(), tower.open_seams(), tower.plan().seams.size(), tower.clumps(), threads);
        CHECK(tower.clumps() > 5 && (first.empty() || now == first));
        first = now;
    }
}

}  // namespace

int main() {
    test_beam_forces();
    test_plank();
    test_pillar();
    test_legs();
    test_momentum();
    test_joined_once();
    test_energy();
    test_falls();
    test_pieces_sleep();
    test_same_on_threads();
    std::println("break_test: all good");
}

// Bodies made of several solids: they weigh, turn, fall and stand as one, and everybody finds their parts.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <print>
#include <stdexcept>
#include <vector>

#include "engine/rigid/weight.hpp"
#include "engine/rigid/world.hpp"
#include "engine/tests/check.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60;
const Place kFar{300'000, 60, -200'000};

float size(Vec3 v) { return std::sqrt(dot(v, v)); }
Setup box(Place at, Vec3 half, float density = 500, Quat turn = {}) { return {.solid = {.half = half}, .where = {at, turn}, .density = density}; }
void floor_under(World& world, Place at, float friction = 0.6f) { world.add({.solid = {.half = {50, 1, 50}}, .where = {at + Vec3{0, -1, 0}, {}}, .density = 0, .friction = friction}); }

std::vector<Setup> table(Place at, float turn = 0) {  // 1.2 x 0.8 m, 0.74 m high, `at` is the floor under its middle
    const Quat q = turn_about({0, 1, 0}, turn);
    std::vector<Setup> out{box(at + Vec3{0, 0.72f, 0}, {0.6f, 0.02f, 0.4f}, 600, q)};
    for (const auto& [x, z] : {std::array{-1.0f, -1.0f}, {1.0f, -1.0f}, {-1.0f, 1.0f}, {1.0f, 1.0f}}) {
        out.push_back(box(at + turned(q, {x * 0.55f, 0.35f, z * 0.35f}), {0.03f, 0.35f, 0.03f}, 600, q));
    }
    return out;
}

// Cut into 27 parts and put together again, a block is as heavy and as hard to turn about every axis as before, however it lies.
void test_weight() {
    const Vec3 half{0.9f, 0.3f, 0.6f};
    const Quat lies = turn_about(unit(Vec3{1, 2, -0.5f}), 1.1f);
    std::vector<Heavy> parts;
    for (int i = 0; i < 27; ++i) {
        const Vec3 at{static_cast<float>(i % 3 - 1) * 0.6f, static_cast<float>(i / 3 % 3 - 1) * 0.2f, static_cast<float>(i / 9 - 1) * 0.4f};
        parts.push_back({weight_of({.half = half * (1.0f / 3)}, 700), {Vec3{4, -1, 2} + turned(lies, at), lies}});
    }
    const Together all = together(parts);
    const Weight one = weight_of({.half = half}, 700);
    CHECK(std::abs(all.weight.mass / one.mass - 1) < 1e-5f && size(all.at.at - Vec3{4, -1, 2}) < 1e-5f);
    const auto table_of = [](const Weight& w, Quat turn) { return matrix(turn) * scaling(w.heavy) * flipped(matrix(turn)); };
    const Mat3 got = table_of(all.weight, all.at.turn), wanted = table_of(one, lies);
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(size(got.row[i] - wanted.row[i]) < 1e-4f * one.heavy.x);
    }
    CHECK(throws<std::invalid_argument>([] { together({}); }));
}

// Thrown and spinning, two halves fly exactly as the block that they make, and what cannot change does not.
void test_flight() {
    World world;
    const Vec3 velocity{3, 6, -2}, spin{2, 5, 1};
    const Quat lies = turn_about(unit(Vec3{0.3f, 1, 0.2f}), 0.7f);
    Setup block = box(kFar, {0.8f, 0.1f, 0.3f}, 500, lies);
    block.velocity = velocity, block.spin = spin;
    const BodyId one = world.add(block);
    const Place beside = kFar + Vec3{0, 0, 20};
    const std::array halves{box(beside + turned(lies, {-0.4f, 0, 0}), {0.4f, 0.1f, 0.3f}, 500, lies), box(beside + turned(lies, {0.4f, 0, 0}), {0.4f, 0.1f, 0.3f}, 500, lies)};
    const BodyId two = world.add_whole(halves, velocity, spin);
    const Vec3 before = world.angular_momentum(two);
    CHECK(world.bodies() == 2 && world.limbs(two) == 2 && world.limbs(one) == 0 && std::abs(world.mass(two) - world.mass(one)) < 1e-3f);
    float most = 0;
    for (int i = 0; i < 120; ++i) {
        world.step(kStep);
        most = std::max(most, size((world.where(world.limb(two, 1)).at + Vec3{0, 0, -20}) - world.where(one).put({0.4f, 0, 0})));
    }
    std::println("two halves fly {:.2f} mm beside the block that they make, after 2 s and {:.1f} m", most * 1000, size(world.where(two).at - beside));
    CHECK(most < 0.02f && size(world.angular_momentum(two) - before) < 1e-3f * size(before));
    CHECK(size(world.velocity(world.limb(two, 0)) - (world.velocity(two) + cross(world.spin(two), world.where(world.limb(two, 0)).at - world.where(two).at))) < 1e-4f);
}

// A shelf that sticks out of its foot stands until its middle is beyond the foot's edge.
void test_tips() {
    // The foot is 0.4 m wide and weighs as much as each 0.4 m of the arm, which begins above it: a foot and n more beside.
    for (const auto& [length_of_arm, stands] : {std::pair{0.35f, true}, {0.45f, false}}) {
        World world;
        floor_under(world, kFar);
        const Setup foot = box(kFar + Vec3{0, 0.2f, 0}, {0.2f, 0.2f, 0.2f});
        const float m = 0.4f * 0.4f * 0.4f, arm = length_of_arm * 0.4f * 0.4f, middle = arm * (0.2f + length_of_arm / 2) / (m + arm);
        CHECK((middle < 0.2f) == stands);
        const BodyId it = world.add_whole(std::array{foot, box(kFar + Vec3{0.2f + length_of_arm / 2, 0.25f, 0}, {length_of_arm / 2, 0.2f, 0.2f})});
        for (int i = 0; i < 180; ++i) {
            world.step(kStep);
        }
        const float leans = std::acos(std::clamp(turned(world.where(world.limb(it, 0)).turn, {0, 1, 0}).y, -1.0f, 1.0f));
        std::println("an arm of {} m: its middle is {:.3f} m beside the foot's, whose edge is at 0.2; it leans by {:.3f}", length_of_arm, middle, leans);
        CHECK(stands ? leans < 0.01f : leans > 0.05f);
        CHECK(world.asleep(it));
    }
}

void test_table() {
    World world;
    floor_under(world, kFar);
    const BodyId it = world.add_whole(table(kFar)), top = world.limb(it, 0), leg = world.limb(it, 4);
    const BodyId crate = world.add(box(kFar + Vec3{0.3f, 0.95f, 0}, {0.2f, 0.2f, 0.2f}));
    CHECK(world.whole(top) == it && world.whole(crate) == crate && world.alive(top) && !world.remove(top));
    // Between the legs there is nothing: a ball rolls through under it.
    const BodyId ball = world.add({.solid = {.shape = Shape::ball, .half = {0.15f, 0.15f, 0.15f}}, .where = {kFar + Vec3{0, 0.16f, 3}, {}}, .velocity = {0, 0, -3}});
    for (int i = 0; i < 240; ++i) {
        world.step(kStep);
    }
    CHECK(world.asleep(it) && world.asleep(top) && world.asleep(crate) && size(world.where(top).at - (kFar + Vec3{0, 0.72f, 0})) < 0.01f);
    CHECK(world.where(ball).at.z < kFar.z - 1 && std::abs(world.where(crate).at.y - kFar.y - 0.94) < 0.01);
    // Whoever asks finds the part, and from there the whole.
    const auto met = world.first_on(kFar + Vec3{0.55f, 0.3f, 3}, {0, 0, -4});
    CHECK(met && met->body == leg && world.whole(met->body) == it && std::abs(met->part - (3 - 0.38f) / 4) < 1e-3f);
    CHECK(!world.first_on(kFar + Vec3{0.3f, 0.3f, 3}, {0, 0, -4}) && world.first_on(kFar + Vec3{0.55f, 0.3f, 3}, {0, 0, -2.8f}, 0, {.but = it}) == std::nullopt);
    // A push on a leg is one on the whole, there.
    const Vec3 push{0, 0, -9}, arm = world.where(leg).at - world.where(it).at;
    CHECK(std::abs(world.gives(leg, {}, {0, 0, -1}) - world.gives(it, arm, {0, 0, -1})) < 1e-6f);
    const float gives = world.gives(leg, {}, {0, 0, -1});
    world.push(leg, push);
    CHECK(!world.asleep(it) && !world.asleep(crate) && std::abs(world.velocity(leg).z + 9 * gives) < 1e-4f && std::abs(world.velocity(it).z + 9 / world.mass(it)) < 1e-4f);
    CHECK(world.remove(it) && !world.alive(top) && !world.alive(leg) && !world.alive(it));
    for (int i = 0; i < 120; ++i) {
        world.step(kStep);
    }
    CHECK(std::abs(world.where(crate).at.y - kFar.y - 0.2) < 0.02 && world.bodies() == 3);
    // Hung by a limb it hangs as a whole. One part without weight, and it never moves.
    const BodyId hangs = world.add_whole(table(kFar + Vec3{5, 5, 0})), nail = world.add(box(kFar + Vec3{5, 9, 0}, {0.1f, 0.1f, 0.1f}, 0));
    world.connect({.kind = JointKind::rope, .a = nail, .b = world.limb(hangs, 0), .at = world.where(nail).at, .end = world.where(world.limb(hangs, 0)).at, .high = 3.3f});
    std::vector<Setup> stays = table(kFar + Vec3{-5, 5, 0});
    stays[2].density = 0;
    const BodyId floats = world.add_whole(stays);
    const Place was = world.where(floats).at;
    for (int i = 0; i < 240; ++i) {
        world.step(kStep);
    }
    CHECK(world.mass(floats) == 0 && size(world.where(floats).at - was) == 0 && world.where(hangs).at.y > kFar.y + 5);
    CHECK(throws<std::invalid_argument>([&] { world.add_whole({}); }));
}

// Something fast does not get through a part, and a whole that is fast does not get through the floor.
void test_fast() {
    World world;
    floor_under(world, kFar);
    const BodyId it = world.add_whole(table(kFar));
    const BodyId ball = world.add({.solid = {.shape = Shape::ball, .half = {0.05f, 0.05f, 0.05f}}, .where = {kFar + Vec3{0.1f, 4, 0.1f}, {}}, .velocity = {0, -200, 0}});
    const BodyId falls = world.add_whole(table(kFar + Vec3{8, 30, 0}, 0.4f), {0, -150, 0}, {3, 0, 4});
    double low = 1e9;
    for (int i = 0; i < 240; ++i) {
        world.step(kStep);
        CHECK(i > 3 || world.where(ball).at.y > kFar.y + 0.6);
        for (std::size_t k = 0; k < world.limbs(falls); ++k) {
            low = std::min(low, world.where(world.limb(falls, k)).at.y - kFar.y);
        }
    }
    std::println("a table that hits the floor with 540 km/h: no part's middle came lower than {:.3f} m", low);
    CHECK(low > 0 && size(world.where(it).at - kFar) < 5);
}

// A heap of tables comes to rest, and does the same on any number of threads.
void test_heap() {
    std::vector<Place> first;
    for (const int threads : {1, 8}) {
        World world;
        floor_under(world, kFar);
        std::vector<BodyId> all;
        for (int i = 0; i < 40; ++i) {
            all.push_back(world.add_whole(table(kFar + Vec3{static_cast<float>(i % 4) * 0.9f, 0.5f + static_cast<float>(i) * 0.45f, static_cast<float>(i % 3) * 0.6f}, static_cast<float>(i))));
        }
        Jobs jobs(static_cast<unsigned>(threads));
        int rests = 0;
        for (int i = 0; i < 1200; ++i) {
            world.step(kStep, &jobs);
            rests = world.awake() > 0 ? i + 1 : rests;
        }
        std::vector<Place> now;
        double low = 1e9;
        for (const BodyId id : all) {
            now.push_back(world.where(id).at);
            low = std::min(low, world.where(id).at.y - kFar.y);
        }
        std::println("a heap of 40 tables on {} threads: all lie still after {:.1f} s", threads, static_cast<double>(rests) / 60);
        CHECK(low > 0.02 && rests < 1200 && (first.empty() || now == first));
        first = now;
    }
}

}  // namespace

int main() {
    test_weight();
    test_flight();
    test_tips();
    test_table();
    test_fast();
    test_heap();
    std::println("whole_test: all good");
}

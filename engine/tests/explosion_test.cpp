// Explosions: as hard as the formula says, not through walls or hills, and the same on any number of threads.
#include "engine/rigid/explosion.hpp"

#include <chrono>
#include <cmath>
#include <memory>
#include <numbers>
#include <print>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/rigid/on_way.hpp"
#include "engine/rigid/ray.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60;
const Solid kCrate{.half = {0.5f, 0.5f, 0.5f}}, kBall{.shape = Shape::ball, .half = {0.5f, 0, 0}};

float size(Vec3 v) { return std::sqrt(dot(v, v)); }
BodyId body(World& world, const Solid& solid, Place at, float density = 500, Quat turn = {}) {
    Setup s;
    s.solid = solid, s.where = {at, turn}, s.density = density;
    return world.add(s);
}

// A tiny ball just before the place where a line enters must be outside, one just behind it inside; and where it never enters, all of it is outside.
void test_rays() {
    Dice dice(7);
    int met = 0;
    for (int i = 0; i < 3000; ++i) {
        const auto between = [&](float low, float high) { return low + (high - low) * static_cast<float>(dice.next(10'000)) / 10'000; };
        const auto any = [&](float most) { return Vec3{between(-most, most), between(-most, most), between(-most, most)}; };
        const Solid solid{.shape = static_cast<Shape>(i % 3), .half = {between(0.1f, 1), between(0.1f, 1), between(0.1f, 1)}};
        const Solid point{.shape = Shape::ball, .half = {0.0005f, 0, 0}};
        const Vec3 axis = any(1), from = any(3), way = (any(1) - from) * 2;
        const Quat turn = turn_about(axis * (1 / size(axis)), between(-3, 3));
        const Transform here{{}, turn};
        const auto nearer = [&](float share, float reach) { return touches(solid, here, point, Transform{Place{} + (from + way * share), {}}, reach); };
        const float at = enters(solid, turn, from, way), little = 0.003f / size(way);
        if (nearer(0, 0)) {
            continue;
        }
        const float until = at < 1 ? at - 3 * little : 1;
        for (int k = 0; k <= 40; ++k) {
            CHECK(until <= 0 || !nearer(until * static_cast<float>(k) / 40, -0.001f));  // the line may graze an edge, and the ball is a little thicker
        }
        if (at < 1) {
            ++met;
            CHECK(nearer(at, 0.001f));
        }
    }
    std::println("rays: {} of 3000 met what they were sent at", met);
    CHECK(met > 1000);
    CHECK(enters(kCrate, {}, {}, {5, 0, 0}) == 1 && enters(kBall, {}, {}, {5, 0, 0}) == 1);  // from inside it is not seen
    CHECK(enters(kCrate, {}, {-2, 0, 0}, {-5, 0, 0}) == 1 && enters(kBall, {}, {-2, 0, 0}, {-5, 0, 0}) == 1);  // nor behind one's back
}

// Far away the wave is as good as flat. Then a crate is pushed with its face, 1 square metre, and a ball with two thirds of its shadow.
void test_formula() {
    for (const double far : {0.0, 300'000.0}) {
        const Explosion e{.at = {far, 50, -far}, .strength = 1000, .reach = 100};
        for (const float metres : {20.0f, 40.0f}) {
            World world(Rules{.gravity = {}});
            const BodyId crate = body(world, kCrate, e.at + Vec3{metres, 0, 0}), heavy = body(world, kCrate, e.at + Vec3{0, metres, 0}, 1000), ball = body(world, kBall, e.at + Vec3{0, 0, metres});
            const std::vector<Blown> blown = explode(world, e);
            CHECK(blown.size() == 3 && blown[0].body == crate && blown[2].body == ball && blown[0].seen == 1);
            const float face = blast(e, metres - 0.5f), shadow = blast(e, metres - 0.35f) * std::numbers::pi_v<float> * 0.25f * 2 / 3;
            CHECK(std::abs(world.velocity(crate).x * world.mass(crate) / face - 1) < 0.01f);
            CHECK(std::abs(world.velocity(heavy).y * 2 / world.velocity(crate).x - 1) < 0.001f);  // twice as heavy: half as fast
            CHECK(std::abs(world.velocity(ball).z * world.mass(ball) / shadow - 1) < 0.02f);
            CHECK(size(world.spin(crate)) < 0.001f && size(world.spin(ball)) < 0.001f);
        }
    }
    const Explosion e{.at = {}, .reach = 10};
    CHECK(blast(e, 10) == 0 && blast(e, 9.9f) < 1 && std::abs(blast(e, 0) / blast(e, 0.5f) - 1) < 0.01f);
    CHECK(std::abs(blast(e, 1) / 1000 - 1) < 0.03f);
}

// Below its middle: it tips over away from the blast. And a pole is hit as well as a crate of its size would be.
void test_turns() {
    World world(Rules{.gravity = {}});
    const BodyId tall = body(world, {.half = {0.3f, 1, 0.3f}}, {2, 1, 0}), pole = body(world, {.shape = Shape::capsule, .half = {0.3f, 0.7f, 0}}, {-2, 1, 0});
    explode(world, {.at = {0, 0, 0}});
    CHECK(world.velocity(tall).x > 0.5f && world.spin(tall).z > 0.2f && std::abs(world.spin(tall).x) < 0.001f);
    CHECK(world.velocity(pole).x < -0.3f && world.spin(pole).z < -0.1f);
}

void test_shelter() {
    const auto speed = [](auto build) {
        World world(Rules{.gravity = {}});
        build(world);
        const BodyId crate = body(world, kCrate, {5, 0.5, 0});
        const std::vector<Blown> blown = explode(world, {.at = {0, 0.5, 0}});
        return std::pair(size(world.velocity(crate)), blown.empty() ? 0.0f : blown.back().seen);
    };
    const auto open = speed([](World&) {});
    const auto wall = speed([](World& w) { body(w, {.half = {0.1f, 2, 2}}, {2.5, 1, 0}, 0); });
    const auto half = speed([](World& w) { body(w, {.half = {0.1f, 2, 2}}, {2.5, 1, 2}, 0); });
    const auto turned_wall = speed([](World& w) { body(w, {.half = {2, 2, 0.1f}}, {2.5, 1, 0}, 0, turn_about({0, 1, 0}, std::numbers::pi_v<float> / 2)); });
    // A ridge of triangles: up to the edge at x = 2.5, z from -5 to 5, and down again.
    const std::vector<Vec3> corners{{1, 0, -5}, {1, 0, 5}, {2.5f, 3, -5}, {2.5f, 3, 5}, {4, 0, -5}, {4, 0, 5}};
    const std::vector<std::uint32_t> triangles{0, 1, 2, 2, 1, 3, 2, 3, 4, 4, 3, 5};
    const auto ridge = speed([&](World& w) {
        Setup s;
        s.ground = std::make_shared<Ground>(corners, triangles), s.density = 0;
        w.add(s);
    });
    CHECK(open.first > 0.2f && open.second == 1);
    CHECK(wall.first == 0 && turned_wall.first == 0 && ridge.first == 0 && wall.second == 0);
    CHECK(half.first > 0.3f * open.first && half.first < 0.7f * open.first && half.second > 0.3f && half.second < 0.7f);
    std::println("shelter: {:.3f} m/s in the open, {:.3f} behind half a wall, {:.3f} behind a wall, {:.3f} behind a hill", open.first, half.first, wall.first, ridge.first);
}

// A pile that sleeps is woken, the same on one thread and on eight; and while it flies apart nothing breaks.
void test_pile() {
    std::vector<Vec3> first;
    for (const unsigned threads : {1U, 8U}) {
        Jobs jobs(threads);
        World world;
        body(world, {.half = {60, 0.5f, 60}}, {0, -0.5, 0}, 0);
        std::vector<BodyId> crates;
        for (int i = 0; i < 1000; ++i) {
            crates.push_back(body(world, {.half = {0.25f, 0.25f, 0.25f}}, {(i % 10 - 4.5) * 0.7, 0.25 + i / 100 * 0.5, (i / 10 % 10 - 4.5) * 0.7}));
        }
        for (int i = 0; i < 120; ++i) {
            world.step(kStep, &jobs);
        }
        CHECK(world.awake() == 0);
        const auto before = std::chrono::steady_clock::now();
        const std::vector<Blown> blown = explode(world, {.at = {0, 0.2, 0}, .strength = 4000}, &jobs);
        const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before).count();
        CHECK(!blown.empty() && world.awake() > 0);
        for (int i = 0; i < 60; ++i) {
            world.step(kStep, &jobs);
        }
        std::vector<Vec3> now;
        for (const BodyId id : crates) {
            now.push_back(world.where(id).at - Place{});
            CHECK(world.where(id).at.y > 0 && std::isfinite(size(now.back())));
        }
        std::println("pile: {} threads, {} of 1000 crates pushed in {:.2f} ms", threads, blown.size(), took);
        CHECK(first.empty() || first == now);
        first = now;
    }
}

}  // namespace

int main() {
    test_rays();
    test_formula();
    test_turns();
    test_shelter();
    test_pile();
    std::println("explosion: all good");
}

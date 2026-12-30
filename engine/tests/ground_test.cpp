// Bodies on ground of triangles, without a single block: against formulas, over seams that nobody may feel, in valleys, on ridges, and thrown
// at it as fast as a bullet train.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <print>
#include <stdexcept>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/rigid/world.hpp"
#include "engine/tests/check.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60;
float length(Vec3 v) { return std::sqrt(dot(v, v)); }

// Ground over a square of `cells` by `cells` cells, each `edge` wide, in the middle of which lies the origin. `high(x, z)` in metres.
template <typename High>
std::shared_ptr<const Ground> land(int cells, float edge, const High& high) {
    std::vector<Vec3> corners;
    std::vector<std::uint32_t> triangles;
    const int across = cells + 1;
    for (int z = 0; z < across; ++z) {
        for (int x = 0; x < across; ++x) {
            const float at_x = (static_cast<float>(x) - static_cast<float>(cells) / 2) * edge, at_z = (static_cast<float>(z) - static_cast<float>(cells) / 2) * edge;
            corners.push_back({at_x, high(at_x, at_z), at_z});
        }
    }
    for (int z = 0; z < cells; ++z) {
        for (int x = 0; x < cells; ++x) {
            const auto name = [&](int by_x, int by_z) { return static_cast<std::uint32_t>((z + by_z) * across + x + by_x); };
            const std::uint32_t a = name(0, 0), b = name(0, 1), c = name(1, 1), d = name(1, 0);
            if ((x + z) % 2 == 0) {  // cut now one way, now the other
                triangles.insert(triangles.end(), {a, b, c, a, c, d});
            } else {
                triangles.insert(triangles.end(), {a, b, d, b, c, d});
            }
        }
    }
    return std::make_shared<const Ground>(corners, triangles);
}
float flat(float, float) { return 0; }
float hills(float x, float z) { return 1.5f * std::sin(x * 0.35f) * std::cos(z * 0.3f) + 0.4f * std::sin(x * 1.1f + z * 0.7f); }

BodyId lay(World& world, std::shared_ptr<const Ground> ground, Transform where = {}, float friction = 0.6f) {
    Setup s;
    s.ground = std::move(ground), s.where = where, s.friction = friction;
    return world.add(s);
}
Setup crate(Place at, Vec3 half = {0.5f, 0.5f, 0.5f}) { return {.solid = {.half = half}, .where = {at, {}}}; }
Setup ball(Place at, float radius) { return {.solid = {.shape = Shape::ball, .half = {radius, 0, 0}}, .where = {at, {}}}; }

void test_wrong_ground() {
    const std::vector<Vec3> corners{{0, 0, 0}, {0, 0, 1}, {1, 0, 0}};
    const auto refused = [&](std::vector<Vec3> c, std::vector<std::uint32_t> t) {
        try {
            const Ground ground(c, t);
        } catch (const std::invalid_argument&) {
            return true;
        }
        return false;
    };
    CHECK(refused(corners, {0, 1, 3}) && refused(corners, {0, 1}) && refused({{0, 0, 0}, {0, NAN, 1}, {1, 0, 0}}, {0, 1, 2}));
    CHECK(!refused(corners, {0, 1, 2}) && !refused({}, {}));
    CHECK(Ground(corners, std::vector<std::uint32_t>{0, 1, 2, 0, 0, 1}).triangles() == 1);  // the second has no area
    World world;
    lay(world, std::make_shared<const Ground>(std::vector<Vec3>{}, std::vector<std::uint32_t>{}));
    world.add(crate({0, 1, 0}));
    world.step(kStep);  // on no ground at all everything falls
    CHECK(world.contacts().empty());
}

// Ten boxes on each other stand for a minute on triangles smaller than they are, here and 300 km out.
void test_stack() {
    for (const Place at : {Place{0, 0, 0}, Place{300000.3, 0, -299999.7}}) {
        World world;
        lay(world, land(30, 0.37f, flat), {at, {}});
        std::vector<BodyId> boxes;
        for (int i = 0; i < 10; ++i) {
            boxes.push_back(world.add(crate({at.x + 0.1, at.y + 0.5 + i, at.z})));
        }
        float sideways = 0, sunk = 0;
        int asleep = -1;
        for (int i = 1; i <= 60 * 60; ++i) {
            world.step(kStep);
            for (std::size_t k = 0; k < boxes.size(); ++k) {
                const Vec3 off = world.where(boxes[k]).at - Place{at.x + 0.1, at.y + 0.5 + static_cast<double>(k), at.z};
                sideways = std::max(sideways, length({off.x, 0, off.z})), sunk = std::max(sunk, std::abs(off.y));
            }
            asleep = asleep < 0 && world.awake() == 0 ? i : asleep;
        }
        std::println("ten boxes on triangles at x = {}: {:.5f} m sideways, {:.4f} m down, asleep after {:.2f} s", at.x, static_cast<double>(sideways), static_cast<double>(sunk), asleep / 60.0);
        CHECK(sideways < 1e-3f && sunk < 0.06f && asleep > 0 && asleep < 180);
    }
}

// A crate and a ball go far over flat triangles. No seam may be felt: they stop where the formula says, and never hop.
void test_seams() {
    for (const float turn : {0.0f, 0.3f, 0.7854f}) {
        World world;
        lay(world, land(120, 0.45f, flat), {}, 0.3f);
        Setup s = crate({-24, 0.4, 0.13}, {0.4f, 0.4f, 0.4f});
        s.friction = 0.3f, s.velocity = {12, 0, 0}, s.where.turn = looking(turn, 0);
        const BodyId id = world.add(s);
        float hop = 0, up = 0, tipped = 0;
        for (int i = 0; i < 60 * 8; ++i) {
            world.step(kStep);
            hop = std::max(hop, static_cast<float>(world.where(id).at.y) - 0.4f), up = std::max(up, world.velocity(id).y);
            tipped = std::max(tipped, 1 - turned(world.where(id).turn, {0, 1, 0}).y);
        }
        const double way = world.where(id).at.x + 24, formula = 12.0 * 12 / (2 * 0.3 * 9.81);
        std::println("a crate, turned by {:.2f}, slides {:.2f} m, the formula says {:.2f}; hop {:.4f} m, aside {:.3f} m", static_cast<double>(turn), way, formula, static_cast<double>(hop), world.where(id).at.z - 0.13);
        CHECK(std::abs(way - formula) < 0.5 && hop < 0.002f && up < 0.05f && tipped < 1e-4f && std::abs(world.where(id).at.z - 0.13) < 0.05 && world.asleep(id));
    }
    // A ball loses a little where it begins to roll, on any ground. Seams may not add to that: one block without any is the measure.
    struct Rolled {
        Place at;
        float hop = 0, slower = 0;
    };
    const auto roll = [](bool triangles) {
        World world;
        if (triangles) {
            lay(world, land(120, 0.45f, flat));
        } else {
            Setup block = crate({0, -0.5, 0}, {50, 0.5f, 50});
            block.density = 0;
            world.add(block);
        }
        Setup s = ball({-24, 0.3, 0.11}, 0.3f);
        s.velocity = {6, 0, 0.5f}, s.spin = {0.5f / 0.3f, 0, -6 / 0.3f}, s.rolling = 0;
        const BodyId id = world.add(s);
        Rolled result;
        for (int i = 0; i < 60 * 6; ++i) {
            world.step(kStep);
            result.hop = std::max(result.hop, std::abs(static_cast<float>(world.where(id).at.y) - 0.3f));
            result.slower = std::max(result.slower, std::abs(length(world.velocity(id)) - std::sqrt(36.25f)));
        }
        result.at = world.where(id).at;
        return result;
    };
    const Rolled seams = roll(true), block = roll(false);
    std::println("a ball rolls {:.3f} m over triangles and {:.3f} m over one block, without any loss it would be 36; up or down {:.4f} and {:.4f} m, speed off by {:.4f} and {:.4f} m/s", seams.at.x + 24, block.at.x + 24,
                 static_cast<double>(seams.hop), static_cast<double>(block.hop), static_cast<double>(seams.slower), static_cast<double>(block.slower));
    CHECK(length(seams.at - block.at) < 0.005f && std::abs(seams.at.x - 12) < 0.1 && seams.hop < block.hop + 0.0005f && seams.slower < block.slower + 0.001f);
}

// On a slope with friction f a box slides with g (sin - f cos), or stays; a ball without rolling friction rolls with 5/7 g sin.
void test_slope() {
    const float slant = 0.4f, fall = std::tan(slant);
    const auto slope = land(80, 0.7f, [&](float x, float) { return -x * fall; });
    const auto run = [&](Setup s, float friction, bool lie_flat) {
        World world;
        lay(world, slope, {}, friction);
        s.friction = friction, s.rolling = 0;
        s.where.turn = lie_flat ? turn_about({0, 0, 1}, -slant) : Quat{};
        const float above = lie_flat ? s.solid.half.y : s.solid.half.x;
        const Place start = Place{-20, 20 * static_cast<double>(fall), 0.2} + Vec3{std::sin(slant), std::cos(slant), 0} * above;
        s.where.at = start;
        const BodyId id = world.add(s);
        for (int i = 0; i < 120; ++i) {
            world.step(kStep);
        }
        return static_cast<double>(length(world.where(id).at - start));
    };
    const double g = 9.81, sine = std::sin(0.4), cosine = std::cos(0.4);
    const double slid = run(crate({}, {0.4f, 0.3f, 0.5f}), 0.2f, true), stayed = run(crate({}, {0.4f, 0.3f, 0.5f}), 0.6f, true), rolled = run(ball({}, 0.35f), 0.6f, false);
    const double slides = 2 * g * (sine - 0.2 * cosine), rolls = 2 * g * sine * 5 / 7;
    std::println("in 2 s down a slope: a crate {:.3f} m, the formula says {:.3f}; with more friction {:.4f}; a ball {:.3f} m, the formula says {:.3f}", slid, slides, stayed, rolled, rolls);
    CHECK(std::abs(slid - slides) < 0.02 * slides && stayed < 0.01 && std::abs(rolled - rolls) < 0.02 * rolls);
}

// In a valley a body is held from two sides at once, and comes to rest there; from a ridge it slides to one side, and never sinks in.
void test_valley_and_ridge() {
    const auto deepest = [](World& world, BodyId id, float sign) {
        float deep = 0;
        for (const Vec3 corner : {Vec3{1, 1, 1}, {1, 1, -1}, {1, -1, 1}, {1, -1, -1}, {-1, 1, 1}, {-1, 1, -1}, {-1, -1, 1}, {-1, -1, -1}}) {
            const Place at = world.where(id).put(corner * 0.5f);
            deep = std::max(deep, sign * std::abs(static_cast<float>(at.x)) - static_cast<float>(at.y));
        }
        return deep;
    };
    {
        World world;
        lay(world, land(40, 0.5f, [](float x, float) { return std::abs(x); }));
        const BodyId box = world.add(crate({0.3, 2, 0.1})), round = world.add(ball({-0.2, 2, 3}, 0.5f));
        for (int i = 0; i < 60 * 8; ++i) {
            world.step(kStep);
        }
        std::vector<Vec3> ways;
        for (const World::Contact& c : world.contacts()) {
            if (c.b == round.slot) {
                ways.push_back(c.away);
            }
        }
        const Place at = world.where(round).at;
        std::println("in a valley: the ball lies at {:.4f}, {:.4f}, held from {} sides; the crate is {:.4f} m deep in the ground", at.x, at.y, ways.size(), static_cast<double>(deepest(world, box, 1)));
        CHECK(world.asleep(box) && world.asleep(round) && ways.size() == 2 && std::abs(at.x) < 0.01 && std::abs(at.y - 0.5 * std::sqrt(2.0)) < 0.01);
        CHECK(deepest(world, box, 1) < 0.01f);
    }
    World world;
    lay(world, land(40, 0.5f, [](float x, float) { return -std::abs(x); }), {}, 0.1f);
    Setup s = crate({0.05, 0.5, 0.1});
    s.friction = 0.1f;
    const BodyId box = world.add(s);
    float worst = 0;
    for (int i = 0; i < 60 && world.where(box).at.x < 8; ++i) {
        world.step(kStep);
        worst = std::max(worst, deepest(world, box, -1));
    }
    std::println("on a ridge: it slid to x = {:.2f} and was never deeper than {:.4f} m in the ground", world.where(box).at.x, static_cast<double>(worst));
    CHECK(world.where(box).at.x > 0.5 && worst < 0.03f);
}

// It has one side. What comes from below passes, so that under a bridge nobody is caught by its upper side.
void test_one_side() {
    World world({.gravity = {}});
    lay(world, land(10, 1, flat));
    Setup up = ball({0.2, -3, 0.1}, 0.2f), down = ball({2.2, 3, 0.1}, 0.2f);
    up.velocity = {0, 5, 0}, down.velocity = {0, -5, 0};
    const BodyId one = world.add(up), other = world.add(down);
    for (int i = 0; i < 90; ++i) {
        world.step(kStep);
    }
    CHECK(std::abs(world.where(one).at.y - 4.5) < 0.01 && std::abs(world.where(other).at.y - 0.2) < 0.01);
}

// At 100 m/s and in hills: from every side, turning, and small ones as well. Nobody gets through.
void test_fast() {
    const auto ground = land(100, 0.6f, hills);
    int thrown = 0, lost = 0;
    for (const Shape shape : {Shape::ball, Shape::box}) {
        for (const float half : {0.05f, 0.2f, 0.5f}) {
            World world;
            lay(world, ground);
            std::vector<BodyId> all;
            for (int i = 0; i < 100; ++i) {
                const float round = static_cast<float>(i) * 2.4f, steep = 0.15f + static_cast<float>(i % 10) * 0.14f;  // radians
                const Vec3 way{std::cos(steep) * std::cos(round), -std::sin(steep), std::cos(steep) * std::sin(round)};
                const Vec3 to{static_cast<float>(i % 10) * 2 - 9, 0, static_cast<float>(i / 10) * 2 - 9};
                Setup s = shape == Shape::ball ? ball({}, half) : crate({}, {half, half * 0.6f, half * 1.3f});
                const Vec3 from = to + Vec3{0, hills(to.x, to.z), 0} - way * (4 / std::sin(steep) > 14 ? 14 : 4 / std::sin(steep));
                if (from.y - hills(from.x, from.z) < 1.5f) {
                    continue;  // it would begin in a hill
                }
                s.where.at = Place{} + from, s.velocity = way * 100, s.spin = {3, 9, -5};
                all.push_back(world.add(s));
            }
            for (int i = 0; i < 90; ++i) {
                world.step(kStep);
                for (const BodyId id : all) {
                    const Place at = world.where(id).at;
                    const bool over = std::abs(at.x) < 29 && std::abs(at.z) < 29;  // of the land. Beyond it everything falls
                    if (over && static_cast<float>(at.y) < hills(static_cast<float>(at.x), static_cast<float>(at.z)) - 0.1f) {  // triangles cut the hills' tops a little
                        ++lost;
                    }
                }
            }
            thrown += static_cast<int>(all.size());
        }
    }
    std::println("thrown at hills with 100 m/s: {}, of which under the ground in any step: {}", thrown, lost);
    CHECK(thrown > 300 && lost == 0);
}

// A heap of crates and balls rolls down the hills into a hollow: the same on 1, 4 and 16 threads to the last bit, nobody deep in anything, and after
// 24 s all asleep. The last to roll out are balls; a single crate that trembled would keep the whole heap awake.
void test_heap_and_threads() {
    const auto ground = land(100, 0.6f, hills);
    std::vector<Place> first;
    for (const unsigned threads : {1U, 4U, 16U}) {
        Jobs jobs(threads);
        World world;
        lay(world, ground);
        std::vector<BodyId> all;
        for (int i = 0; i < 400; ++i) {
            const Place at{(i % 10) * 1.3 - 6, 4 + (i / 100) * 1.4, (i / 10 % 10) * 1.3 - 6};
            Setup s = i % 3 == 0 ? ball(at, 0.4f) : crate(at, {0.3f, 0.4f, 0.5f});
            s.where.turn = i % 3 == 0 ? Quat{} : looking(static_cast<float>(i), static_cast<float>(i) * 0.7f);
            all.push_back(world.add(s));
        }
        const auto began = std::chrono::steady_clock::now();
        for (int i = 0; i < 60 * 24; ++i) {
            world.step(kStep, &jobs);
        }
        const std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - began;
        float deep = 0;
        int under = 0;
        for (const World::Contact& c : world.contacts()) {
            for (int i = 0; i < c.count; ++i) {
                deep = std::max(deep, -c.point[static_cast<std::size_t>(i)].gap);
            }
        }
        std::vector<Place> places;
        for (const BodyId id : all) {
            const Place at = world.where(id).at;
            places.push_back(at);
            under += static_cast<float>(at.y) < hills(static_cast<float>(at.x), static_cast<float>(at.z)) + 0.15f;
        }
        std::println("400 bodies in the hills on {} threads: {:.2f} ms a step, {} still awake after 24 s, at most {:.4f} m in each other", threads, took.count() / 1440, world.awake(), static_cast<double>(deep));
        CHECK(under == 0 && deep < 0.015f && world.awake() == 0);
        first = first.empty() ? places : first;
        CHECK(first == places);
    }
}

}  // namespace

int main() {
    test_wrong_ground();
    test_stack();
    test_seams();
    test_slope();
    test_valley_and_ridge();
    test_one_side();
    test_fast();
    test_heap_and_threads();
}

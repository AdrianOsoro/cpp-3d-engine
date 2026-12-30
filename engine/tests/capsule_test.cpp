// Capsules: where they touch, against distances found by trying thousands of points; how they fall, roll and rest, against formulas; and in a heap.
#include <algorithm>
#include <cmath>
#include <memory>
#include <print>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/rigid/world.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60;
float length(Vec3 v) { return std::sqrt(dot(v, v)); }
Solid pill(float radius, float half_line) { return {.shape = Shape::capsule, .half = {radius, half_line, 0}}; }

// How far a point is from the surface of a solid that lies in the middle, not turned; below 0 inside.
float distance(const Solid& s, Vec3 p) {
    if (s.shape == Shape::box) {
        const Vec3 d{std::abs(p.x) - s.half.x, std::abs(p.y) - s.half.y, std::abs(p.z) - s.half.z};
        const Vec3 out{std::max(d.x, 0.0f), std::max(d.y, 0.0f), std::max(d.z, 0.0f)};
        return length(out) + std::min(0.0f, std::max({d.x, d.y, d.z}));
    }
    const float half = s.shape == Shape::capsule ? s.half.y : 0;
    return length(p - Vec3{0, std::clamp(p.y, -half, half), 0}) - s.half.x;
}

// Solids that are apart: the gap must be the smallest distance along the line, less the skin. Solids in each other: moved along `away` by what the
// touch says they only just touch.
void test_against_trying() {
    Dice dice;
    const auto some = [&](float low, float high) { return low + (high - low) * static_cast<float>(dice.next(10'001)) / 10'000; };
    const auto any_turn = [&] { return evened(Quat{some(-1, 1), some(-1, 1), some(-1, 1), some(-1, 1) + 0.01f}); };
    float worst_gap = 0, worst_deep = 0;
    int apart = 0, inside = 0;
    for (int i = 0; i < 30'000; ++i) {
        const Solid a = i % 3 == 0 ? Solid{.half = {some(0.1f, 1), some(0.1f, 1), some(0.1f, 1)}} : i % 3 == 1 ? Solid{.shape = Shape::ball, .half = {some(0.1f, 1), 0, 0}} : pill(some(0.1f, 0.5f), some(0, 1));
        const Solid b = pill(some(0.1f, 0.5f), some(0, 1));
        const Quat turn_a = any_turn(), turn_b = any_turn();
        const float far = i % 2 == 0 ? 2 : 0.7f;
        const Vec3 offset{some(-far, far), some(-far, far), some(-far, far)};
        const auto least = [&](Vec3 at) {
            const Vec3 line = turned(turn_b, {0, b.half.y, 0});
            float best = 1e9f;
            for (int k = -200; k <= 200; ++k) {
                best = std::min(best, distance(a, turned(back(turn_a), at + line * (static_cast<float>(k) / 200))));
            }
            return best - b.half.x;
        };
        const float truth = least(offset);
        const Touch t = touch(a, turn_a, b, turn_b, offset, 10), other = touch(b, turn_b, a, turn_a, Vec3{} - offset, 10);
        CHECK(t.count > 0 && other.count == t.count && length(other.away + t.away) < 1e-3f && std::abs(length(t.away) - 1) < 1e-4f);
        float gap = 1e9f;
        for (int k = 0; k < t.count; ++k) {
            gap = std::min(gap, t.point[static_cast<std::size_t>(k)].gap);
        }
        if (truth > 0.001f) {
            ++apart;
            worst_gap = std::max(worst_gap, std::abs(gap - truth));
        } else if (truth < -0.001f) {
            ++inside;
            worst_deep = std::max(worst_deep, std::abs(least(offset - t.away * gap)));
        }
    }
    std::println("{} pairs apart: the gap is off by {:.4f} m at most; {} in each other: moved out as told they are {:.4f} m from touching at most", apart, worst_gap, inside, worst_deep);
    CHECK(apart > 10'000 && inside > 10'000 && worst_gap < 0.004f && worst_deep < 0.03f);
}

// The same with one triangle, whose edges all stick out.
void test_triangle() {
    Dice dice;
    const auto some = [&](float low, float high) { return low + (high - low) * static_cast<float>(dice.next(10'001)) / 10'000; };
    const std::vector<Vec3> corner{{-1, 0, -0.8f}, {-0.7f, 0, 1}, {1.2f, 0, 0.1f}};
    const Ground ground(corner, std::vector<std::uint32_t>{0, 1, 2});
    float worst = 0;
    int seen = 0;
    std::vector<Touch> found;
    for (int i = 0; i < 20'000; ++i) {
        const Solid s = pill(some(0.1f, 0.4f), some(0, 0.8f));
        const Quat turn = evened(Quat{some(-1, 1), some(-1, 1), some(-1, 1), some(-1, 1) + 0.01f});
        const Vec3 at{some(-2, 2), some(0.05f, 1.5f), some(-2, 2)}, line = turned(turn, {0, s.half.y, 0});
        if (at.y < std::abs(line.y) + 0.01f) {
            continue;  // it would go through
        }
        float truth = 1e9f;
        for (int u = 0; u <= 60; ++u) {
            for (int v = 0; v <= 60 - u; ++v) {
                const Vec3 p = corner[0] + (corner[1] - corner[0]) * (static_cast<float>(u) / 60) + (corner[2] - corner[0]) * (static_cast<float>(v) / 60) - at;
                const float on = s.half.y > 0 ? std::clamp(dot(p, line) / dot(line, line), -1.0f, 1.0f) : 0;
                truth = std::min(truth, length(p - line * on));
            }
        }
        found.clear();
        ground.touch(s, turn, at, 5, found);
        float gap = 1e9f;
        for (const Touch& t : found) {
            for (int k = 0; k < t.count; ++k) {
                gap = std::min(gap, t.point[static_cast<std::size_t>(k)].gap);
            }
        }
        ++seen;
        worst = std::max(worst, std::abs(gap - (truth - s.half.x)));
    }
    std::println("{} times over a triangle: the gap is off by {:.4f} m at most", seen, worst);
    CHECK(seen > 10'000 && worst < 0.012f);  // of which 0.01 are the steps in which points are tried
}

std::shared_ptr<const Ground> land(int cells, float edge, auto high) {
    std::vector<Vec3> corners;
    std::vector<std::uint32_t> triangles;
    for (int z = 0; z <= cells; ++z) {
        for (int x = 0; x <= cells; ++x) {
            const float at_x = (static_cast<float>(x) - static_cast<float>(cells) / 2) * edge, at_z = (static_cast<float>(z) - static_cast<float>(cells) / 2) * edge;
            corners.push_back({at_x, high(at_x, at_z), at_z});
            if (x < cells && z < cells) {
                const auto a = static_cast<std::uint32_t>(z * (cells + 1) + x), b = a + static_cast<std::uint32_t>(cells) + 1;
                triangles.insert(triangles.end(), {a, b, b + 1, a, b + 1, a + 1});
            }
        }
    }
    return std::make_shared<const Ground>(corners, triangles);
}
float hills(float x, float z) { return 1.5f * std::sin(x * 0.35f) * std::cos(z * 0.3f) + 0.4f * std::sin(x * 1.1f + z * 0.7f); }

void add_floor(World& world, bool triangles, float slant = 0) {
    Setup s;
    if (triangles) {
        s.ground = land(100, 0.6f, [&](float x, float) { return -x * std::tan(slant); });
    } else {
        s.solid.half = {40, 0.5f, 40}, s.density = 0;
        s.where = {Place{} + Vec3{-std::sin(slant), -std::cos(slant), 0} * 0.5f, turn_about({0, 0, 1}, -slant)};
    }
    world.add(s);
}

// Lying across a slope it rolls: g sin / (1 + I / m r^2), over triangles and over one block. And on the flat it keeps its speed over all seams.
void test_roll() {
    const Solid s = pill(0.3f, 0.6f);
    const float r = 0.3f, h = 0.6f, middle = 2 * h, ends = 4.0f / 3 * r;  // both by pi r^2
    const double share = static_cast<double>((middle / 2 + ends * 0.4f) / (middle + ends)), slant = 0.3;
    for (const bool triangles : {true, false}) {
        World world;
        add_floor(world, triangles, static_cast<float>(slant));
        Setup roll{.solid = s, .where = {{-18, 18 * std::tan(slant) + 0.3 / std::cos(slant), 0.2}, turn_about({1, 0, 0}, 1.5707963f)}, .rolling = 0};
        const BodyId id = world.add(roll);
        for (int i = 0; i < 120; ++i) {
            world.step(kStep);
        }
        const double went = static_cast<double>(length(world.where(id).at - roll.where.at)), formula = 2 * 9.81 * std::sin(slant) / (1 + share);
        World level;
        add_floor(level, triangles);
        Setup flat{.solid = s, .where = {{-15, 0.3, 0.2}, turn_about({1, 0, 0}, 1.5707963f)}, .velocity = {5, 0, 0}, .spin = {0, 0, -5 / 0.3f}, .rolling = 0};
        const BodyId on = level.add(flat);
        float hop = 0;
        for (int i = 0; i < 300; ++i) {
            level.step(kStep);
            hop = std::max(hop, std::abs(static_cast<float>(level.where(on).at.y) - 0.3f));
        }
        const double way = level.where(on).at.x + 15, aside = level.where(on).at.z - 0.2;
        std::println("{}: rolls {:.3f} m down in 2 s, the formula says {:.3f}; on the flat {:.3f} m of 25, {:.4f} m aside, up or down {:.4f} m", triangles ? "triangles" : "one block", went, formula, way, aside, hop);
        CHECK(std::abs(went - formula) < 0.02 * formula && std::abs(way - 25) < 0.15 && std::abs(aside) < 0.02 && hop < 0.006f);
    }
}

// Dropped upright and a little slanted it falls over and lies; dropped on another across, it stays there.
void test_rest() {
    for (const bool triangles : {true, false}) {
        World world;
        add_floor(world, triangles);
        const BodyId falls = world.add({.solid = pill(0.25f, 0.5f), .where = {{0, 1, 0}, turn_about({0, 0, 1}, 0.05f)}});
        const BodyId under = world.add({.solid = pill(0.25f, 0.5f), .where = {{5, 0.25, 0}, turn_about({1, 0, 0}, 1.5707963f)}});
        const BodyId crate = world.add({.solid = {.half = {0.4f, 0.2f, 0.4f}}, .where = {{5, 0.71, 0}, {}}});
        for (int i = 0; i < 60 * 10; ++i) {
            world.step(kStep);
        }
        const float flat = std::abs(turned(world.where(falls).turn, {0, 1, 0}).y);
        std::println("{}: fallen over it lies at {:.4f} m and slants by {:.4f}; the crate on another lies at {:.4f}; awake: {}", triangles ? "triangles" : "one block", world.where(falls).at.y, flat, world.where(crate).at.y, world.awake());
        CHECK(world.awake() == 0 && std::abs(world.where(falls).at.y - 0.25) < 0.006 && flat < 0.02f && world.where(under).at.y > 0.24);
    }
}

// Of all three shapes, in the hills: nobody deep in anything, all asleep in the end, and the same on any number of threads.
void test_heap() {
    std::vector<Place> first;
    for (const unsigned threads : {1U, 16U}) {
        Jobs jobs(threads);
        World world;
        Setup ground;
        ground.ground = land(100, 0.6f, hills);
        world.add(ground);
        std::vector<BodyId> all;
        for (int i = 0; i < 300; ++i) {
            const Place at{(i % 10) * 1.3 - 6, 4 + (i / 100) * 1.6, (i / 10 % 10) * 1.3 - 6};
            Setup s{.solid = i % 3 == 0 ? pill(0.3f, 0.4f) : i % 3 == 1 ? Solid{.half = {0.3f, 0.4f, 0.5f}} : Solid{.shape = Shape::ball, .half = {0.4f, 0, 0}}, .where = {at, looking(static_cast<float>(i), static_cast<float>(i) * 0.7f)}};
            all.push_back(world.add(s));
        }
        for (int i = 0; i < 60 * 30; ++i) {
            world.step(kStep, &jobs);
        }
        float deep = 0;
        for (const World::Contact& c : world.contacts()) {
            for (int i = 0; i < c.count; ++i) {
                deep = std::max(deep, -c.point[static_cast<std::size_t>(i)].gap);
            }
        }
        std::vector<Place> places;
        int under = 0;
        for (const BodyId id : all) {
            const Place at = world.where(id).at;
            places.push_back(at);
            under += static_cast<float>(at.y) < hills(static_cast<float>(at.x), static_cast<float>(at.z)) + 0.15f;
        }
        std::println("a heap of 300 of three shapes on {} threads: {} awake after 30 s, {:.4f} m in each other at most, {} under the ground", threads, world.awake(), deep, under);
        CHECK(world.awake() == 0 && deep < 0.015f && under == 0);
        first = first.empty() ? places : first;
        CHECK(first == places);
    }
}

// A capsule is round: what flies close past it, where the corner of the box round it would be, flies on undisturbed.
void test_close_past() {
    World world({.gravity = {}});
    Setup s;
    s.solid = {.shape = Shape::capsule, .half = {0.1f, 0.5f, 0}}, s.where = {{0, 0, 0}, {}};
    world.add(s);
    std::vector<BodyId> pellets;
    const Vec3 way = unit({1, 0, 1}), aside = unit({1, 0, -1});
    s.solid = {.shape = Shape::ball, .half = {0.01f, 0, 0}};
    for (int i = 0; i < 20; ++i) {  // none begins where another did, so that each is somewhere else when its step ends
        s.velocity = way * (3 + static_cast<float>(i)), s.where = {Place{} + way * -2 + aside * 0.135f + Vec3{0, 0.05f * static_cast<float>(i) - 0.5f, 0}, {}};
        pellets.push_back(world.add(s));
    }
    float worst = 0;
    for (int k = 1; k <= 60; ++k) {
        world.step(1.0f / 60);
        for (std::size_t i = 0; i < pellets.size(); ++i) {
            const float gone = dot(world.where(pellets[i]).at - Place{}, way) + 2, wanted = (3 + static_cast<float>(i)) * static_cast<float>(k) / 60;
            worst = std::max(worst, std::abs(gone - wanted));
        }
    }
    std::println("pellets that fly 2.5 cm past a capsule are {:.2f} mm from their way at most", worst * 1000);
    CHECK(worst < 1e-3f);
}

}  // namespace

int main() {
    test_against_trying();
    test_triangle();
    test_roll();
    test_rest();
    test_close_past();
    test_heap();
}

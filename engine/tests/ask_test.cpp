// What one can ask the world: lines and balls against distances that are calculated anew at hundreds of points of each way, layers, and what it costs.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <optional>
#include <print>
#include <vector>

#include "engine/rigid/world.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

float length(Vec3 v) { return std::sqrt(dot(v, v)); }

// From a point to the surface of a solid in the middle, below 0 inside.
float distance(const Solid& s, Quat turn, Vec3 p) {
    p = turned(back(turn), p);
    if (s.shape == Shape::box) {
        const Vec3 d{std::abs(p.x) - s.half.x, std::abs(p.y) - s.half.y, std::abs(p.z) - s.half.z};
        return length({std::max(d.x, 0.0f), std::max(d.y, 0.0f), std::max(d.z, 0.0f)}) + std::min(0.0f, std::max({d.x, d.y, d.z}));
    }
    const float half = s.shape == Shape::capsule ? s.half.y : 0;
    return length(p - Vec3{0, std::clamp(p.y, -half, half), 0}) - s.half.x;
}

struct Chance {
    Dice dice{7};
    float next(float low, float high) { return low + (high - low) * static_cast<float>(dice.next(100001)) / 100000; }
    Vec3 point(float far) { return {next(-far, far), next(-far, far), next(-far, far)}; }
    Quat turn() { return turn_about(unit(point(1) + Vec3{0, 1e-3f, 0}), next(0, 6)); }
};

// The box as twelve triangles.
std::shared_ptr<const Ground> as_ground(Vec3 h) {
    std::vector<Vec3> corners;
    for (int i = 0; i < 8; ++i) {
        corners.push_back({(i & 1) != 0 ? h.x : -h.x, (i & 2) != 0 ? h.y : -h.y, (i & 4) != 0 ? h.z : -h.z});
    }
    const std::vector<std::uint32_t> triangles{0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5, 0, 1, 5, 0, 5, 4, 2, 6, 7, 2, 7, 3, 0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6};
    return std::make_shared<const Ground>(corners, triangles);
}

// Every way ends at the surface, and nowhere before was it nearer. A solid and the same as ground of triangles.
void test_ways() {
    Chance chance;
    int met = 0;
    float off = 0;
    for (int i = 0; i < 6000; ++i) {
        const auto shape = static_cast<Shape>(i % 3);
        const Solid solid{.shape = shape, .half = {chance.next(0.1f, 1), chance.next(0.1f, 1), chance.next(0.1f, 1)}};
        const Quat turn = chance.turn();
        const float radius = i % 2 == 0 ? 0 : chance.next(0.01f, 0.8f);
        const Vec3 from = chance.point(3), way = chance.point(3) * chance.next(0.2f, 1) - from * chance.next(0, 2);
        const Place middle{300000, 40, -200000};
        for (const bool triangles : {false, true}) {
            if (triangles && shape != Shape::box) {
                continue;
            }
            World world;
            Setup s;
            s.solid = solid, s.where = {middle, turn}, s.density = 0;
            s.ground = triangles ? as_ground(solid.half) : nullptr;
            const BodyId id = world.add(s);
            const std::optional<Met> found = world.first_on(middle + from, way, radius);
            if (distance(solid, turn, from) <= radius + 1e-3f) {  // begins in it
                continue;
            }
            const float part = found ? found->part : 1;
            for (int k = 0; k <= 200; ++k) {
                CHECK(distance(solid, turn, from + way * (part * static_cast<float>(k) / 200)) > radius - 2e-3f);
            }
            if (!found) {
                continue;
            }
            ++met;
            const Vec3 ball = from + way * found->part;
            off = std::max({off, std::abs(distance(solid, turn, ball) - radius), std::abs(distance(solid, turn, found->at - middle)), length(found->at - middle + found->out * radius - ball)});
            CHECK(found->body == id && std::abs(length(found->out) - 1) < 1e-4f && dot(found->out, way) < 1e-3f * length(way));
            // Away from it is where the distance grows fastest; on a box's edge a line may take either face.
            CHECK(distance(solid, turn, ball + found->out * 0.01f) - radius > (radius > 0 ? 0.0095f : 0.006f));
        }
    }
    std::println("{} ways met something, {:.2f} mm from where it is at most", met, off * 1000);
    CHECK(met > 2000 && off < 0.04f / 10);
}

// The nearest of many, only of the layers asked for, and never oneself.
void test_whom() {
    World world;
    const auto wall = [&](double x, std::uint32_t layers) {
        Setup s;
        s.solid.half = {0.1f, 1, 1}, s.where = {{x, 0, 0}, {}}, s.density = 0, s.layers = layers;
        return world.add(s);
    };
    const BodyId far = wall(6, 1), glass = wall(2, 2), near = wall(4, 1 | 4);
    const Place from{0, 0, 0};
    const Vec3 way{10, 0, 0};
    CHECK(world.first_on(from, way)->body == glass && std::abs(world.first_on(from, way)->part - 0.19f) < 1e-5f);
    CHECK(world.first_on(from, way, 0, {.layers = 1})->body == near && world.first_on(from, way, 0.4f, {.layers = 1, .but = near})->body == far);
    CHECK(world.first_on(from, way, 0, {.layers = 4})->body == near && !world.first_on(from, way, 0, {.layers = 8}));
    CHECK(!world.first_on(from, {1.8f, 0, 0}) && world.first_on(from, {1.8f, 0, 0}, 0.2f));
    CHECK(world.first_on({2, 0, 0}, way)->body == near);  // from inside one looks out
    std::vector<Meeting> all, some;
    const Solid box{.shape = Shape::box, .half = {3, 0.5f, 0.5f}};
    world.meet(box, {{4, 0, 0}, {}}, 0, all), world.meet(box, {{4, 0, 0}, {}}, 0, some, {.layers = 1, .but = near});
    const auto has = [](const std::vector<Meeting>& list, BodyId id) { return std::ranges::any_of(list, [&](const Meeting& m) { return m.body == id; }); };
    CHECK(has(all, far) && has(all, glass) && has(all, near) && has(some, far) && !has(some, glass) && !has(some, near));
    world.remove(glass);
    CHECK(world.first_on(from, way)->body == near);
}

void measure() {
    World world;
    Chance chance;
    for (int i = 0; i < 2000; ++i) {
        Setup s;
        s.solid = {.shape = static_cast<Shape>(i % 3), .half = {0.5f, 0.5f, 0.5f}}, s.where = {Place{} + chance.point(60), chance.turn()};
        world.add(s);
    }
    for (const float radius : {0.0f, 0.4f}) {
        const auto from = std::chrono::steady_clock::now();
        int met = 0;
        for (int i = 0; i < 2000; ++i) {
            met += world.first_on(Place{} + chance.point(50), chance.point(20), radius) ? 1 : 0;
        }
        std::println("one of 2000 bodies on a way, radius {}: {:.1f} us each, {} of 2000 met one", radius, std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - from).count() / 2000, met);
    }
}

}  // namespace

int main() {
    test_ways();
    test_whom();
    measure();
    std::println("ask_test: all good");
}

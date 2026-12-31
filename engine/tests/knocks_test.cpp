// What the physics tells of knocks is compared with what a fall must give: the speed from its height, the push from its weight.
#include <cmath>
#include <vector>

#include "engine/rigid/effects/knocks.hpp"
#include "engine/tests/check.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

BodyId put(World& world, const Solid& solid, Place at, float density) {
    Setup s{.solid = solid, .where = {at, {}}};
    s.density = density;
    return world.add(s);
}

void one_fall_is_one_knock() {
    for (const Shape shape : {Shape::box, Shape::ball}) {
        World world;
        const BodyId floor = put(world, {.half = {5, 0.5f, 5}}, {0, -0.5, 0}, 0);
        const BodyId thing = put(world, {.shape = shape, .half = {0.25f, 0.25f, 0.25f}}, {1, 0.25 + 1.25, 0}, 400);
        std::vector<Knock> all;
        Knocks knocks;
        for (int i = 0; i < 300; ++i) {
            world.step(1.0f / 60);
            all.append_range(knocks.find(world, 0.35f));
        }
        CHECK(!all.empty());
        const Knock& first = all.front();
        const float fell = std::sqrt(2 * 9.81f * 1.25f);
        CHECK(std::abs(first.speed - fell) < 0.25f);  // up to a step and a half of gravity
        CHECK(std::abs(first.heavy() - world.mass(thing)) < 0.08f * world.mass(thing));  // it stopped, and its weight is told by that
        CHECK(first.a == floor && first.b == thing && first.away.y > 0.99f);
        CHECK(std::abs(first.at.y) < 0.02 && std::abs(first.at.x - 1) < 0.3);
        CHECK(all.size() <= 2);  // and then it lies there for four seconds and is not heard
    }
}

void a_push_from_the_side() {
    World world({.gravity = {}});
    const BodyId one = put(world, {.shape = Shape::ball, .half = {0.2f, 0, 0}}, {0, 0, 0}, 1000), two = put(world, {.shape = Shape::ball, .half = {0.2f, 0, 0}}, {1, 0, 0}, 1000);
    world.push(one, {3 * world.mass(one), 0, 0});
    std::vector<Knock> all;
    Knocks knocks;
    for (int i = 0; i < 60; ++i) {
        world.step(1.0f / 60);
        all.append_range(knocks.find(world, 0.35f));
    }
    CHECK(all.size() == 1 && std::abs(all[0].speed - 3) < 0.01f && std::abs(all[0].away.x - 1) < 0.01f);
    CHECK(std::abs(all[0].push - world.mass(two) * world.velocity(two).x) < 0.02f * all[0].push);
    CHECK(std::abs(all[0].at.x - 0.8) < 0.06);  // where the surface of the second one was
}

}  // namespace

int main() {
    one_fall_is_one_knock();
    a_push_from_the_side();
}

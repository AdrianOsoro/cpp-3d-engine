// What steady forces do to bodies, World::carry(): none drives a body through a wall, however light it is and however hard it is pushed.
#include <algorithm>
#include <array>
#include <cmath>
#include <print>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/rigid/world/world.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/rigid_land.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60;

Setup box(Place at, Vec3 half, float density) { return {.solid = {.half = half}, .where = {at, {}}, .density = density}; }

// How near to the face of a wall the middle of something that weighs 1 g comes in a second, while a force presses it on from a standstill.
double nearest(World& world, BodyId id, Vec3 force, Vec3 out) {
    constexpr double kWide = 150;  // so far to the side the wall is still there
    double least = 1000;
    for (int i = 0; i < 60; ++i) {
        world.carry(id, force, {});
        world.step(kStep);
        const Vec3 at = world.where(id).at - Place{};
        if (const double over = dot(at, out); length(at - out * dot(at, out)) < kWide) {
            least = std::min(least, over);
        } else {
            break;  // it has slid along to the end
        }
    }
    return least;
}

// Before the first step nothing but the force says that it will get there; later it presses harder than a contact can hold. However finely a step is cut,
// it stays outside: a cube and a ball, alone and as limb of a whole, straight and at a slant, at a box and at ground of triangles.
void test_pushed_at_wall() {
    const auto land = rigid_land::land(10, 40, rigid_land::flat);
    int pushed = 0, through = 0;
    double least = 1000;
    for (const int parts : {1, 2, 4, 8, 16}) {
        for (const float force : {0.1f, 0.3f, 1.0f, 3.0f, 10.0f, 100.0f, 1000.0f}) {
            for (const float side : {0.0f, 0.5f}) {
                for (int kind = 0; kind < 8; ++kind) {
                    for (const double from : {0.9, 0.6, 0.13}) {
                        const bool is_ball = (kind & 1) != 0, is_limb = (kind & 2) != 0, is_land = (kind & 4) != 0;
                        World world({.gravity = {}, .parts = parts});
                        Setup wall = box({0, -0.1, 0}, {200, 0.1f, 200}, 0);
                        wall.where.at = is_land ? Place{} : wall.where.at, wall.ground = is_land ? land : nullptr;
                        world.add(wall);
                        Setup s = box({0.3, from, 0.1}, {0.05f, 0.05f, 0.05f}, 1);
                        s.solid.shape = is_ball ? Shape::ball : Shape::box;
                        const BodyId id = is_limb ? world.add_whole(std::array{s}) : world.add(s);
                        const double over = nearest(world, id, unit(Vec3{side, -1, 0}) * force, {0, 1, 0});
                        ++pushed, through += over <= 0 ? 1 : 0;
                        least = std::min(least, over);
                    }
                }
            }
        }
    }
    std::println("{} cubes and balls of 1 g pushed at a wall with up to 1000 N: {} went through; the middle of one came within {:.4f} m of its face", pushed, through, least);
    CHECK(through == 0);
}

// Forces change nothing about this: on any number of threads all ends the same, to the last bit.
void test_threads() {
    std::vector<Transform> first;
    for (const unsigned threads : {1u, 4u, 16u}) {
        Jobs jobs(threads);
        World world;
        world.add(box({0, -0.5, 0}, {100, 0.5f, 100}, 0));
        std::vector<BodyId> ids;
        for (int i = 0; i < 400; ++i) {
            ids.push_back(world.add(box({i % 20 * 0.5, 0.2 + i % 3 * 0.3, i / 20 * 0.5}, {0.1f, 0.1f, 0.1f}, 1 + static_cast<float>(i % 7) * 50)));
        }
        for (int step = 0; step < 120; ++step) {
            for (std::size_t i = 0; i < ids.size(); ++i) {
                const float some = static_cast<float>(i % 11) - 5;
                world.carry(ids[i], {some * 0.3f, static_cast<float>(i % 5) * -2, some * -0.2f}, {0, some * 0.01f, 0});
            }
            world.step(kStep, threads == 1 ? nullptr : &jobs);
        }
        for (std::size_t i = 0; i < ids.size(); ++i) {
            const Transform& w = world.where(ids[i]);
            if (threads == 1) {
                first.push_back(w);
            } else {
                CHECK(w.at == first[i].at && w.turn == first[i].turn);
            }
        }
    }
}

// Looking farther ahead must not invent walls: one that is pushed just as hard past the edge of a wall flies on as if it were not there.
void test_pushed_past_edge() {
    for (const int parts : {1, 4, 16}) {
        for (const float force : {1.0f, 10.0f, 100.0f}) {
            std::array<Transform, 2> ends;
            for (const bool is_there : {false, true}) {
                World world({.gravity = {}, .parts = parts});
                if (is_there) {
                    world.add(box({1, 0, 0}, {0.1f, 1, 1}, 0));
                }
                const BodyId id = world.add(box({0, 0, 1.1}, {0.02f, 0.02f, 0.02f}, 15.625f));
                for (int i = 0; i < 20; ++i) {
                    world.carry(id, {force, 0, 0}, {});
                    world.step(kStep);
                }
                ends[is_there ? 1 : 0] = world.where(id);
            }
            CHECK(ends[0].at == ends[1].at && ends[0].turn == ends[1].turn);
        }
    }
}

}  // namespace

int main() {
    test_pushed_at_wall();
    test_pushed_past_edge();
    test_threads();
    std::println("steady forces: all good");
}

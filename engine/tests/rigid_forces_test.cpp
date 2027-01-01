// What steady forces do to bodies, World::carry(): none drives a body through a wall, however light it is and however hard it is pushed. And how fast
// a body may spin.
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

// Three hundred radians a second are 48 turns: a grinder, not a mistake. Nothing may slow it in secret, and where it points must be right as well.
void test_fast_spin() {
    for (const int parts : {1, 2, 4, 8, 16}) {
        for (const Shape shape : {Shape::ball, Shape::box}) {
            World world({.gravity = {}, .parts = parts});
            Setup s = box({}, {0.1f, 0.1f, 0.1f}, 500);
            s.solid.shape = shape, s.spin = {0, 300, 0};
            const BodyId id = world.add(s);
            world.step(kStep);
            CHECK(std::abs(world.spin(id).y - 300) < 0.01f && world.slowed() == 0);
            for (int i = 1; i < 60; ++i) {
                world.step(kStep);
            }
            CHECK(std::abs(world.spin(id).y - 300) < 0.1f && world.slowed() == 0);
        }
    }
    // A plank that tumbles about its stiffest axis keeps its momentum and its energy, or a little too much would grow until it flies about.
    for (const float fast : {20.0f, 100.0f, 180.0f, 300.0f, 1000.0f, 2900.0f}) {
        World world({.gravity = {}});
        Setup s = box({}, {0.5f, 0.05f, 0.2f}, 500);
        s.spin = {fast / 100, fast, fast / 150};
        const BodyId plank = world.add(s);
        const Vec3 first = world.angular_momentum(plank);
        const float energy = dot(first, world.spin(plank));
        for (int i = 0; i < 600; ++i) {
            world.step(kStep);
        }
        const Vec3 now = world.angular_momentum(plank);
        const float momentum_off = length(now - first) / length(first), energy_off = std::abs(dot(now, world.spin(plank)) / energy - 1);
        std::println("a plank with {} radians a second: after 10 s its momentum is off by {:.3f} %, its energy by {:.3f} %", fast, static_cast<double>(momentum_off * 100), static_cast<double>(energy_off * 100));
        CHECK(momentum_off < 0.005f && energy_off < 0.005f && world.slowed() == 0);
    }
    // There is still a most, and the world says when it was needed.
    World mad({.gravity = {}});
    Setup top = box({}, {0.1f, 0.1f, 0.1f}, 500);
    top.spin = {0, 1e5f, 0};
    const BodyId id = mad.add(top);
    mad.step(kStep);
    CHECK(mad.slowed() == 1 && mad.spin(id).y > 3000 && mad.spin(id).y < 1e5f);
    mad.step(kStep);
    CHECK(mad.slowed() == 0);
}

// A hundred that spin fast fall on the ground and against each other: they may only lose energy. When they are as fast as that, the smallest wrong lever shows.
void test_fast_spin_touches() {
    for (const float fast : {150.0f, 300.0f, 1000.0f}) {
        for (const Vec3 half : {Vec3{0.05f, 0.05f, 0.05f}, {0.1f, 0.1f, 0.1f}, {0.1f, 0.03f, 0.1f}}) {
            World world;
            world.add(box({0, -0.5, 0}, {60, 0.5f, 60}, 0));
            std::vector<BodyId> all;
            for (int i = 0; i < 100; ++i) {
                Setup s = box({i % 10 * 0.5, 0.3 + i % 3 * 0.4, i / 10 * 0.5}, half, 500);
                s.solid.shape = half.x < 0.1f ? Shape::ball : Shape::box;
                const float some = static_cast<float>(i);
                s.spin = Vec3{std::cos(some), 0.5f * std::sin(some * 3), std::sin(some)} * fast;
                all.push_back(world.add(s));
            }
            const auto energy = [&] {
                double sum = 0;
                for (const BodyId id : all) {
                    const Vec3 v = world.velocity(id);
                    sum += static_cast<double>(world.mass(id) * dot(v, v) + dot(world.angular_momentum(id), world.spin(id))) / 2 + static_cast<double>(world.mass(id)) * 9.81 * world.where(id).at.y;
                }
                return sum;
            };
            const double first = energy();
            double most = 0;
            for (int i = 0; i < 300; ++i) {
                world.step(kStep);
                most = std::max(most, energy());
            }
            CHECK(most < first * 1.01 && energy() < first / 2);
        }
    }
}

// A force on what sleeps is not lost: it wakes it. But one that is the same in every step and does not move it lets it fall asleep again, and then for good.
void test_forces_on_sleepers() {
    World world;
    world.add(box({0, -0.5, 0}, {50, 0.5f, 50}, 0));
    const BodyId crate = world.add(box({0, 0.5, 0}, {0.5f, 0.5f, 0.5f}, 500)), far = world.add(box({10, 0.5, 0}, {0.5f, 0.5f, 0.5f}, 500));
    const auto steps_awake = [&](int steps, Vec3 force, Vec3 turning) {
        int awake = 0;
        for (int i = 0; i < steps; ++i) {
            world.carry(crate, force, turning);
            world.step(kStep);
            awake += world.asleep(crate) ? 0 : 1;
            CHECK(world.asleep(far) || world.awake() == 2);
        }
        return awake;
    };
    steps_awake(120, {}, {});
    CHECK(world.awake() == 0);
    const auto x = [&] { return world.where(crate).at.x; };
    const double began = x();
    // Its friction holds 0.6 x 500 kg x 9.81 m/s2 = 2943 N.
    const int first = steps_awake(300, {1500, 0, 0}, {});
    CHECK(first > 0 && first < 60 && world.asleep(crate) && world.asleep(far) && std::abs(x() - began) < 0.001);
    CHECK(steps_awake(60, {1501, 0, 0}, {}) == 0);   // hardly another one
    CHECK(steps_awake(1, {}, {}) == 0);              // none for a moment, and the same again
    CHECK(steps_awake(60, {1500, 0, 0}, {}) == 0);
    CHECK(steps_awake(60, {4500, 0, 0}, {}) == 60);  // too much for its friction: 500 kg with 1557 N
    std::println("a sleeping crate that is pushed with 1500 N is awake for {} of 300 steps; with 4500 N it has gone {:.2f} m after a second, the formula says 1.56", first, x() - began);
    CHECK(std::abs(x() - began - 1557.0 / 500 / 2) < 0.1);
    steps_awake(300, {}, {});
    CHECK(world.awake() == 0);
    CHECK(steps_awake(1, {}, {0, 3000, 0}) == 1 && world.spin(crate).y > 0);  // a turning alone as well
    steps_awake(300, {}, {});
    // Two halves that come one after another count as one, and two that cancel each other as none.
    world.carry(crate, {-4500, 0, 0}, {});
    CHECK(steps_awake(1, {4500, 0, 0}, {}) == 0);
    world.carry(crate, {2250, 0, 0}, {});
    CHECK(steps_awake(1, {2250, 0, 0}, {}) == 1 && world.velocity(crate).x > 0.04f);
    // And one on what is gone before the next step wakes nobody, neither its neighbour nor who has its place by then.
    steps_awake(300, {}, {});
    CHECK(world.awake() == 0);
    world.carry(crate, {4500, 0, 0}, {});
    world.remove(crate);
    world.step(kStep);
    CHECK(world.awake() == 0 && world.asleep(far));
}

// Who is woken in the middle of a step, because something hits it, has its steady force in that step as well: what is held up by one does not drop.
void test_hit_while_held_up() {
    World world;
    Setup s = box({0, 5, 0}, {0.5f, 0.5f, 0.5f}, 500);
    s.friction = 0;
    const BodyId held = world.add(s);
    for (int i = 0; i < 60; ++i) {
        world.carry(held, {0, world.mass(held) * 9.81f, 0}, {});
        world.step(kStep);
    }
    CHECK(world.asleep(held));
    s = box({-3, 5, 0}, {0.2f, 0.2f, 0.2f}, 500);
    s.friction = 0, s.velocity = {5, 0, 0}, s.solid.shape = Shape::ball;
    const BodyId ball = world.add(s);
    float falls = 0;
    for (int i = 0; i < 60; ++i) {
        for (const BodyId id : {held, ball}) {
            world.carry(id, {0, world.mass(id) * 9.81f, 0}, {});
        }
        world.step(kStep);
        falls = std::max(falls, std::abs(world.velocity(held).y));
    }
    CHECK(!world.asleep(held) && world.velocity(held).x > 0.1f && falls < 0.01f);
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
    test_fast_spin();
    test_fast_spin_touches();
    test_forces_on_sleepers();
    test_hit_while_held_up();
    test_threads();
    std::println("steady forces: all good");
}

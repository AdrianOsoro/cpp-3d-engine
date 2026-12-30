// Someone who walks where there are no cells: over triangles, boxes, steps and hills, against walls and into corners.
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <print>
#include <vector>

#include "engine/rigid/walker.hpp"
#include "engine/tests/check.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60;
float length(Vec3 v) { return std::sqrt(dot(v, v)); }

std::shared_ptr<const Ground> land(int cells, float edge, const std::function<float(float, float)>& high) {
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
void add_land(World& world, const std::function<float(float, float)>& high, int cells = 100, float edge = 0.6f) {
    Setup s;
    s.ground = land(cells, edge, high);
    world.add(s);
}
float flat(float, float) { return 0; }
void block(World& world, Vec3 low, Vec3 high) {
    Setup s;
    s.solid.half = (high - low) * 0.5f, s.where.at = Place{} + (low + high) * 0.5f, s.density = 0;
    world.add(s);
}

// On the flat it goes as fast as it wishes and stays on the ground over every seam; it jumps as high as it is told.
void test_flat() {
    World world;
    add_land(world, flat);
    Walker w({-20, 0.5, 0.1});
    int in_air = 0;
    double low = 1, high = -1;
    for (int i = 0; i < 60 * 9; ++i) {
        w.step(world, {.velocity = {4, 0, 0.3f}}, kStep);
        if (i > 60) {
            in_air += w.on_ground() ? 0 : 1;
            low = std::min(low, w.feet().y), high = std::max(high, w.feet().y);
        }
    }
    const double x = w.feet().x;
    for (int i = 0; i < 60; ++i) {
        w.step(world, {.velocity = {4, 0, 0.3f}}, kStep);
    }
    const double went = w.feet().x - x;
    double top = 0;
    w.step(world, {.jump = 1.2f}, kStep);
    int air = 1;
    for (; !w.on_ground() && air < 200; ++air) {
        top = std::max(top, w.feet().y);
        w.step(world, {}, kStep);
    }
    std::println("flat: {:.3f} m in a second, feet between {:.4f} and {:.4f} m, {} steps in the air; a jump of 1.2 m went {:.3f} m high and took {} steps", went, low, high, in_air, top, air);
    CHECK(std::abs(went - 4) < 0.01 && in_air == 0 && low > -0.002 && high < 0.012 && std::abs(top - 1.2) < 0.03);
}

// Up and down a slope with the same speed on the flat, never in the air. What is too steep it does not get up, and slides down.
void test_slopes() {
    for (const float degrees : {15.0f, 35.0f, 48.0f, 55.0f, 70.0f}) {
        const float rise = std::tan(degrees * 0.0174533f);
        World world;
        add_land(world, [&](float x, float) { return x < 0 ? 0 : x < 6 ? x * rise : x < 12 ? (12 - x) * rise : 0; });
        Walker w({-3, 0.1, 0.1});
        int in_air = 0;
        double top = 0;
        for (int i = 0; i < 60 * 6; ++i) {
            w.step(world, {.velocity = {3, 0, 0}}, kStep);
            in_air += i > 30 && !w.on_ground() ? 1 : 0;
            top = std::max(top, w.feet().y);
        }
        std::println("slope of {} degrees: after 6 s at x = {:.2f}, at most {:.2f} m high, {} steps in the air", degrees, w.feet().x, top, in_air);
        if (degrees < 50) {
            CHECK(std::abs(w.feet().x - 14.8) < 0.4 && in_air == 0 && top > 5.5 * static_cast<double>(rise));
        } else {
            CHECK(w.feet().x < 0.6 && top < 0.5);
        }
        if (degrees > 50) {  // set down on it, it slides to its foot
            Walker s({4, 4 * static_cast<double>(rise) + 0.3, 0.1});
            for (int i = 0; i < 180; ++i) {
                s.step(world, {}, kStep);
            }
            CHECK(s.feet().x < 0.3 && s.feet().y < 0.2 && s.on_ground());
        }
    }
}

// Steps of boxes, up and down again. One that is too high is a wall.
void test_steps() {
    for (const float high : {0.15f, 0.3f, 0.42f, 0.6f}) {
        World world;
        add_land(world, flat);
        for (int i = 0; i < 6; ++i) {  // six up, a landing, six down
            const float x = static_cast<float>(i) * 0.4f, y = static_cast<float>(i + 1) * high;
            block(world, {x, 0, -2}, {x + 0.4f, y, 2});
            block(world, {6 - x, 0, -2}, {6.4f - x, y, 2});
        }
        block(world, {2.4f, 0, -2}, {4, 6 * high, 2});
        Walker w({-2, 0.1, 0.1});
        double top = 0;
        int in_air = 0;
        for (int i = 0; i < 60 * 5; ++i) {
            w.step(world, {.velocity = {2.5f, 0, 0}}, kStep);
            top = i > 30 ? std::max(top, w.feet().y) : 0;  // set down by then
            in_air += i > 30 && !w.on_ground() ? 1 : 0;
        }
        std::println("steps of {:.2f} m: after 5 s at x = {:.2f}, at most {:.2f} m high, {} steps in the air, now at {:.3f} m", high, w.feet().x, top, in_air, w.feet().y);
        if (high < 0.45f) {
            CHECK(w.feet().x > 8 && std::abs(top - 6 * static_cast<double>(high)) < 0.03 && in_air == 0 && std::abs(w.feet().y) < 0.012);
        } else {
            CHECK(w.feet().x < 0 && top < 0.05);
        }
    }
}

// Along a wall it slides with what is left of its speed; in a corner it stands still and does not tremble; under a low roof it does not get through.
void test_walls() {
    World world;
    add_land(world, flat);
    block(world, {5, 0, -20}, {5.2f, 3, 20});
    Walker w({0, 0.05, -10});
    for (int i = 0; i < 180; ++i) {
        w.step(world, {.velocity = {3, 0, 3}}, kStep);
    }
    const double z = w.feet().z;
    for (int i = 0; i < 60; ++i) {
        w.step(world, {.velocity = {3, 0, 3}}, kStep);
    }
    std::println("along a wall: {:.3f} m in a second, {:.4f} m from it", w.feet().z - z, 4.7 - w.feet().x);
    CHECK(std::abs(w.feet().z - z - 3) < 0.05 && std::abs(4.7 - w.feet().x) < 0.02);
    block(world, {-5, 0, 10}, {6, 3, 10.2f});
    for (int i = 0; i < 300; ++i) {
        w.step(world, {.velocity = {3, 0, 3}}, kStep);
    }
    const Place corner = w.feet();
    double moved = 0;
    for (int i = 0; i < 120; ++i) {
        w.step(world, {.velocity = {3, 0, 3}}, kStep);
        moved = std::max(moved, static_cast<double>(length(w.feet() - corner)));
    }
    std::println("in a corner it moves by {:.5f} m at most", moved);
    CHECK(moved < 0.001 && corner.x < 4.71 && corner.z < 9.71);
    block(world, {-10, 1.6f, -5}, {-5, 2, 5});
    Walker roof({-2, 0.05, 0});
    for (int i = 0; i < 180; ++i) {
        roof.step(world, {.velocity = {-3, 0, 0}}, kStep);
    }
    CHECK(roof.feet().x > -5.1 && std::abs(roof.feet().y) < 0.012);
}

// Five minutes in all directions through hills: always on the ground, where the land is.
void test_hills() {
    const auto hills = [](float x, float z) { return 1.2f * std::sin(x * 0.35f) * std::cos(z * 0.3f) + 0.3f * std::sin(x * 1.1f + z * 0.7f); };
    World world;
    add_land(world, hills, 200, 0.4f);
    Walker w({0.3, 1, 0.2});
    int in_air = 0;
    double low = 1, high = -1, slowest = 100;
    for (int i = 0; i < 60 * 300; ++i) {
        const float way = 2.4f * std::floor(static_cast<float>(i) / 200);
        w.step(world, {.velocity = {4 * std::cos(way), 0, 4 * std::sin(way)}}, kStep);
        if (i < 60) {
            continue;
        }
        const Place at = w.feet();
        const double over = at.y - static_cast<double>(hills(static_cast<float>(at.x), static_cast<float>(at.z)));
        low = std::min(low, over), high = std::max(high, over);
        in_air += w.on_ground() ? 0 : 1;
        slowest = i % 200 > 60 ? std::min(slowest, static_cast<double>(length({w.velocity().x, 0, w.velocity().z}))) : slowest;
    }
    std::println("five minutes in hills: feet {:.3f} to {:.3f} m over the land, {} steps in the air, never slower than {:.2f} m/s of 4", low, high, in_air, slowest);
    CHECK(low > -0.03 && high < 0.15 && in_air == 0 && slowest > 3.9);
}

// Falling with 60 m/s onto thin boxes and thin land: it stops on them. And flung at a thin wall.
void test_fast() {
    World world;
    add_land(world, flat);
    block(world, {-1, 10, -1}, {1, 10.02f, 1});
    Walker on_box({0, 200, 0}), on_land({5, 200, 0});
    for (int i = 0; i < 60 * 8; ++i) {
        on_box.step(world, {}, kStep);
        on_land.step(world, {}, kStep);
    }
    block(world, {8, 0, -5}, {8.02f, 3, 5});
    Walker flung({0, 0.05, 3});
    for (int i = 0; i < 60; ++i) {
        flung.step(world, {.velocity = {100, 0, 0}}, kStep);
    }
    std::println("fallen from 200 m: at {:.3f} on a sheet at 10.02, at {:.3f} on land; run at a sheet at x = 8 with 100 m/s: at {:.3f}", on_box.feet().y, on_land.feet().y, flung.feet().x);
    CHECK(std::abs(on_box.feet().y - 10.02) < 0.012 && std::abs(on_land.feet().y) < 0.012 && flung.feet().x < 7.71);
}

// It pushes a light crate, not a heavy one; stands on a crate, which goes on sleeping; and a ball that hits it is stopped.
void test_others() {
    World world;
    add_land(world, flat);
    const auto crate = [&](Place at, float half, float density) {
        Setup s;
        s.solid.half = {half, half, half}, s.where.at = at, s.density = density;
        return world.add(s);
    };
    const BodyId light = crate({2, 0.3, 0}, 0.3f, 150), heavy = crate({2, 0.5, 5}, 0.5f, 2000), under = crate({0, 0.4, -5}, 0.4f, 500);
    Walker a({0, 0.05, 0}), b({0, 0.05, 5}), c({0, 0.9, -5});
    for (int i = 0; i < 180; ++i) {
        a.step(world, {.velocity = {2, 0, 0}}, kStep);
        b.step(world, {.velocity = {2, 0, 0}}, kStep);
        c.step(world, {}, kStep);
        world.step(kStep);
    }
    std::println("the light crate went {:.2f} m, the heavy one {:.4f} m; on a crate it stands at {:.3f} m, asleep: {}", world.where(light).at.x - 2, world.where(heavy).at.x - 2, c.feet().y, world.asleep(under));
    CHECK(world.where(light).at.x > 3 && a.feet().x < world.where(light).at.x - 0.5 && std::abs(world.where(heavy).at.x - 2) < 0.002 && b.feet().x < 1.21);
    CHECK(std::abs(c.feet().y - 0.8) < 0.015 && world.asleep(under) && c.on_ground());
}

// On a sledge that glides it rides along, and walks on it as on the ground. A ball that rolls at it is stopped and does not go through.
void test_moving() {
    World world;
    add_land(world, flat);
    Setup sledge;
    sledge.solid.half = {3, 0.2f, 1.5f}, sledge.where.at = {-20, 0.2, 0}, sledge.velocity = {2, 0, 0}, sledge.friction = 0;
    const BodyId under = world.add(sledge);
    Setup ball;
    ball.solid = {.shape = Shape::ball, .half = {0.3f, 0, 0}}, ball.where.at = {5, 0.3, 8}, ball.velocity = {-5, 0, 0}, ball.density = 100;
    const BodyId rolls = world.add(ball);
    Walker rides({-20, 0.45, 0}), stands({0, 0.05, 8});
    const auto on_it = [&] { return static_cast<double>(length(rides.feet() - world.where(under).at)); };
    double before = 0, slipped = 0;
    for (int i = 0; i < 300; ++i) {
        rides.step(world, {}, kStep);
        stands.step(world, {}, kStep);
        world.step(kStep);
        before = i == 60 ? on_it() : before;
        slipped = i > 60 ? std::max(slipped, std::abs(on_it() - before)) : slipped;
    }
    const double between = world.where(rolls).at.x - stands.feet().x, back = -stands.feet().x;  // a ball moves 8.3 cm in a step: so much it may step back, and the centimetre that it keeps from everything
    std::println("on a sledge that went {:.2f} m it slipped by {:.4f} m; the ball stopped {:.3f} m from it, and it stepped back {:.3f} m", world.where(under).at.x + 20, slipped, between, back);
    CHECK(world.where(under).at.x > -11 && slipped < 0.02 && rides.on_ground() && between > 0.599 && back < 0.095);
}

// 300 km from the middle of the world it walks to the millimetre as at the middle.
void test_far() {
    std::vector<Vec3> way[2];
    for (const int far : {0, 1}) {
        const Place middle{far * 300'000.0, 0, far * -300'000.0};
        World world;
        Setup s;
        s.ground = land(100, 0.6f, [](float x, float z) { return 0.8f * std::sin(x * 0.4f) * std::cos(z * 0.3f); }), s.where.at = middle;
        world.add(s);
        Setup step;
        step.solid.half = {1, 1, 4}, step.where.at = middle + Vec3{6, 0, 0}, step.density = 0;
        world.add(step);
        Walker w(middle + Vec3{-5, 1.5f, 0.2f});
        for (int i = 0; i < 400; ++i) {
            w.step(world, {.velocity = {3, 0, 0.5f}, .jump = i == 200 ? 1.0f : 0.0f}, kStep);
            way[far].push_back(w.feet() - middle);
        }
    }
    float off = 0;
    for (std::size_t i = 0; i < way[0].size(); ++i) {
        off = std::max(off, length(way[1][i] - way[0][i]));
    }
    std::println("300 km out it is {:.5f} m from where it is at the middle", off);
    CHECK(off < 0.001f);
}

}  // namespace

int main() {
    test_flat();
    test_slopes();
    test_steps();
    test_walls();
    test_hills();
    test_fast();
    test_others();
    test_moving();
    test_far();
}

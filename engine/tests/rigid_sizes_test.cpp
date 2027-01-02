// A world of matchboxes behaves as one of houses. What is four times as large in every way takes twice as long for all that gravity does to it, and as four and two
// are powers of two no float rounds differently: so a scene four times as large, in steps twice as long, has to come out the same to the last bit. Any length or
// speed that somebody writes into the engine without a size to go with it shows here at once.
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <print>
#include <string>
#include <vector>

#include "engine/rigid/world/world.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/rigid_land.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

struct State {
    Transform where;
    Vec3 velocity, spin;
};

struct Tower {
    float edge;
    int high, rate;
    double most;  // by which the highest may come down, in edges
};

// Bodies of 20 cm to 1.4 m fall on each other, if `size` is 1. Lengths go with it, times and speeds with its root.
std::vector<State> play(float size, bool on_triangles, int kinds) {
    const float time = std::sqrt(size);
    World world({.exact = true, .finest = 0.1f * size, .coarsest = 10 * size});
    Setup ground{.solid = {.half = Vec3{50, 1, 50} * size}, .where = {{0, -1.0 * static_cast<double>(size), 0}, {}}, .density = 0};
    if (on_triangles) {
        ground = {};
        ground.ground = rigid_land::land(40, 0.8f * size, [&](float x, float z) { return 0.1f * size * static_cast<float>((static_cast<int>(std::floor(x / size * 3)) ^ static_cast<int>(std::floor(z / size * 2))) & 3); });
    }
    world.add(ground);
    std::vector<BodyId> all;
    for (int i = 0; i < 40; ++i) {
        const float n = static_cast<float>(i);
        const int kind = kinds < 3 ? kinds : i % 3;
        Setup s;
        s.solid = kind == 0   ? Solid{.half = Vec3{0.3f + 0.01f * n, 0.2f, 0.5f} * size}
                  : kind == 1 ? Solid{.shape = Shape::ball, .half = Vec3{0.2f + 0.005f * n, 0, 0} * size}
                              : Solid{.shape = Shape::capsule, .half = Vec3{0.15f, 0.1f + 0.01f * n, 0} * size};
        s.where = {Place{} + Vec3{1.1f * static_cast<float>(i % 4), 1 + 0.45f * n, 0.9f * static_cast<float>(i % 3)} * size, turn_about(unit(Vec3{1, n, 2}), n)};
        s.velocity = Vec3{n / 20 - 1, -2, 0.5f} * time, s.spin = Vec3{n / 10, 2, -n / 20} * (1 / time);
        s.bounce = i % 5 == 0 ? 0.5f : 0;
        all.push_back(world.add(s));
    }
    for (int i = 0; i < 400; ++i) {  // so short that the springs of small ones are as hard as they should be, see World::begin()
        world.step(time / 128);
    }
    std::vector<State> out;
    for (const BodyId id : all) {
        out.push_back({world.where(id), world.velocity(id), world.spin(id)});
    }
    return out;
}

// Who rolls out comes down to 1e-24 m/s, and the square of that is smaller than any float: there the sizes do differ, and there it means standing still.
bool alike(Vec3 a, Vec3 b) { return a == b || (length(a) < 1e-12f && length(b) < 1e-12f); }

void test_to_the_last_bit() {
    for (const bool on_triangles : {false, true}) {
        for (const int kinds : {0, 1, 2, 3}) {
            const std::vector<State> as_is = play(1, on_triangles, kinds);
            for (const float size : {1.0f / 64, 1.0f / 16, 1.0f / 4, 4.0f, 16.0f, 64.0f}) {
                const std::vector<State> other = play(size, on_triangles, kinds);
                const double by = 1 / static_cast<double>(size);
                const float slower = 1 / std::sqrt(size);
                double farthest = 0;
                bool same = true;
                for (std::size_t i = 0; i < other.size(); ++i) {
                    const State &a = as_is[i], &b = other[i];
                    const Place at{b.where.at.x * by, b.where.at.y * by, b.where.at.z * by};
                    farthest = std::max(farthest, static_cast<double>(length(at - a.where.at)));
                    same &= at == a.where.at && b.where.turn == a.where.turn && alike(b.velocity * slower, a.velocity) && alike(b.spin * (1 / slower), a.spin);
                }
                if (!same) {
                    std::println("{} {} times as large: up to {:.3g} m elsewhere", std::array{"boxes", "balls", "capsules", "all kinds"}[static_cast<std::size_t>(kinds)], size, farthest);
                }
                CHECK(same);
            }
        }
    }
}

// Ten dice of a centimetre stand on each other, and ten blocks of a hundred metres. How far a tower gives goes by how long a step is: so small ones want
// more steps, and with those of a game ten dice press each other together by a quarter, though they stand straight and sleep.
void test_towers() {
    for (const auto& [edge, high, rate, most] : {Tower{0.01f, 1, 60, 0.04}, {0.01f, 10, 60, 3}, {0.01f, 10, 600, 0.06}, {0.05f, 10, 240, 0.08}, {1, 10, 60, 0.06}, {10, 10, 60, 0.02}, {100, 10, 60, 0.01}}) {
        World world;
        world.add({.solid = {.half = Vec3{20, 1, 20} * edge}, .where = {{0, -static_cast<double>(edge), 0}, {}}, .density = 0});
        std::vector<BodyId> all;
        for (int i = 0; i < high; ++i) {
            all.push_back(world.add({.solid = {.half = Vec3{edge, edge, edge} * 0.5f}, .where = {{0, static_cast<double>(edge) * (0.5 + i), 0}, {}}, .density = 1000}));
        }
        for (int i = 0; i < 10 * rate; ++i) {
            world.step(1 / static_cast<float>(rate));
        }
        const Place top = world.where(all.back()).at;
        const double sank = ((high - 0.5) * static_cast<double>(edge) - top.y) / static_cast<double>(edge), aside = std::hypot(top.x, top.z) / static_cast<double>(edge);
        std::println("{} of {:g} m, {} steps a second: the highest is {:.4f} of an edge lower and {:.4f} aside, asleep: {}", high, edge, rate, sank, aside, world.asleep(all.back()));
        CHECK(sank > 0 && sank < most && aside < 0.01 && world.asleep(all.back()));
    }
}

// A grain that flies at the floor is still many times its own size away from it when the two are first looked at. Pushed there, halfway between them, it was
// on a lever longer than itself, and one of a few grams left with 768 m/s.
void test_grains() {
    double most = 0;
    for (int i = 0; i < 400; ++i) {
        const float n = static_cast<float>(i);
        World world;
        world.add({.solid = {.half = {50, 1, 50}}, .where = {{0, -1, 0}, {}}, .density = 0, .bounce = 0.8f});
        const BodyId id = world.add({.solid = {.half = {0.011f, 0.006f, 0.008f}}, .where = {{0, 0.5 + 0.001 * i, 0}, turn_about(unit(Vec3{1, n, 2}), n)}, .velocity = {12, -19, -11}, .spin = {12, 4, -14}, .density = 640, .bounce = 0.8f});
        const auto joules = [&] { return 0.5 * world.mass(id) * static_cast<double>(dot(world.velocity(id), world.velocity(id))) + 0.5 * static_cast<double>(dot(world.angular_momentum(id), world.spin(id))) + 9.81 * world.mass(id) * world.where(id).at.y; };
        const double had = joules();
        for (int step = 0; step < 60; ++step) {
            world.step(1.0f / 60);
            most = std::max(most, joules() / had);
        }
    }
    std::println("of 400 grains thrown at the floor none has more than {:.3f} of its energy", most);
    CHECK(most < 1.01);
}

}  // namespace

int main() {
    test_grains();
    test_towers();
    test_to_the_last_bit();
    std::println("large and small: all good");
}

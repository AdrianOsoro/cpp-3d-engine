// The same steps give the same world to the last bit, whatever compiler, settings and processor: its number below is checked by every build of ours, which
// are made with -O3 for this computer, with -O3 for any PC, and with -O1 and the sanitizers. So something of each part of rigid/ happens here: crates, balls and
// people fall, a car steers, a walker walks, a ship floats, a cloth hangs over it all, a wall is blown up.
// Where a change of the physics is meant to change results, this number changes too: run the test and write the new one here. Where it is not, look why.
#include <bit>
#include <cmath>
#include <cstdint>
#include <print>
#include <vector>

#include "engine/rigid/breaking/breakable.hpp"
#include "engine/rigid/effects/explosion.hpp"
#include "engine/rigid/effects/pool.hpp"
#include "engine/rigid/people/doll.hpp"
#include "engine/rigid/people/walker.hpp"
#include "engine/rigid/people/way_map.hpp"
#include "engine/rigid/soft/soft_plans.hpp"
#include "engine/rigid/vehicles/car.hpp"
#include "engine/rigid/world/world.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/rigid_land.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60;
constexpr std::uint64_t kSame = 0x16233dc6b133681eU;

struct Mixed {
    std::uint64_t all = 14695981039346656037U;
    void add(std::uint64_t bits) { all = (all ^ bits) * 1099511628211U; }
    void add(double number) { add(std::bit_cast<std::uint64_t>(number)); }
    void add(Place p) { add(p.x), add(p.y), add(p.z); }
    void add(Vec3 v) { add(static_cast<double>(v.x)), add(static_cast<double>(v.y)), add(static_cast<double>(v.z)); }
    void add(Quat q) { add(Vec3{q.x, q.y, q.z}), add(static_cast<double>(q.w)); }
};

std::uint64_t play() {
    World world;
    rigid_land::add_land(world, [](float x, float z) { return 0.02f * x * z / (1 + 0.1f * (x * x + z * z)); });
    std::vector<BodyId> all;
    for (int i = 0; i < 60; ++i) {
        const float n = static_cast<float>(i);
        Setup s;
        s.solid = i % 3 == 0 ? Solid{.half = {0.3f, 0.2f, 0.5f}} : i % 3 == 1 ? Solid{.shape = Shape::ball, .half = {0.3f, 0, 0}} : Solid{.shape = Shape::capsule, .half = {0.2f, 0.4f, 0.2f}};
        s.where = {{-6 + 0.9 * (i % 5), 1 + 0.5 * i, -6 + 0.8 * (i % 4)}, turn_about(unit(Vec3{1, n, 2}), n)};
        s.spin = {n / 10, 3, -n / 20}, s.density = 300 + 40 * n;
        all.push_back(world.add(s));
    }
    for (std::size_t i = 0; i + 8 < all.size(); i += 8) {
        world.connect({.kind = i % 16 == 0 ? JointKind::hinge : JointKind::ball, .a = all[i], .b = all[i + 7], .at = world.where(all[i]).at, .axis = {0, 0, 1}});
    }
    const Doll doll = add(world, person(), {{6, 2, 6}, turn_about({0, 1, 0}, 1)}, {1, 0, -2});
    all.insert(all.end(), doll.bones.begin(), doll.bones.end());
    const BodyId body = world.add({.solid = {.half = {0.85f, 0.5f, 2}}, .where = {{10, 1.2, 15}, {}}, .velocity = {0, 0, -12}, .density = 180});
    all.push_back(body);
    Car car(world, body, small_car());
    Pool pool({.low = {-25, -2, 8}, .high = {-12, 1.5, 22}, .flow = {0.3f, 0, 0}});
    all.push_back(world.add({.solid = {.half = {1, 0.4f, 2}}, .where = {{-18, 2, 15}, turn_about({0, 0, 1}, 0.4f)}, .density = 400}));
    SoftBody sheet(cloth({.wide = 1.5f, .high = 1.5f, .across = 10, .down = 10}), {{6, 3.2, 6}, turn_about({1, 0, 0}, 1.5f)});
    BreakPlan plan;
    for (int i = 0; i < 24; ++i) {
        plan.parts.push_back({.solid = {.half = {0.25f, 0.15f, 0.1f}}, .at = {{0.5f * static_cast<float>(i % 6), 0.15f + 0.3f * static_cast<float>(i / 6), 0}, {}}, .density = 1800});
    }
    join_flush(plan, mortar);
    Breakable wall(world, plan, {{2, 0.1, -12}, {}});
    Walker walker({-2, 0.5, 8});
    WayMap map;
    Mixed mixed;
    const Way way = map.find(world, {-2, 0, 8}, {8, 0, -3});
    for (const auto& point : way.points) {
        mixed.add(point);
    }
    for (int i = 0; i < 240; ++i) {
        const float round = static_cast<float>(i) * 0.03f;
        pool.act(world, kStep);
        car.drive(world, {.gas = i < 120 ? 1.0f : 0.0f, .brake = i > 180 ? 0.7f : 0.0f, .steer = i % 90 < 45 ? 0.5f : -0.5f}, kStep);
        walker.step(world, {.velocity = {3 * (1 - round / 4), 0, -3 + round}, .jump = i == 100 ? 0.5f : 0}, kStep);
        sheet.act(world, kStep, {2, 0, 1});
        world.step(kStep);
        wall.act(world);
        if (i == 90) {
            for (const Blown& blown : explode(world, {.at = {3, 0.8, -10.5}, .strength = 3000})) {
                mixed.add(blown.push);
            }
        }
        for (const BodyId id : all) {
            mixed.add(world.where(id).at), mixed.add(world.where(id).turn), mixed.add(world.velocity(id)), mixed.add(world.spin(id));
        }
        for (std::size_t part = 0; part < wall.parts(); ++part) {
            if (world.alive(wall.body(part))) {
                mixed.add(world.where(wall.body(part)).at);
            }
        }
        for (const Vec3 point : sheet.points()) {
            mixed.add(point);
        }
        mixed.add(walker.feet());
    }
    std::println("the wall is in {} pieces, the way has {} points, the walker is at {:.2f} {:.2f}", wall.clumps(), way.points.size(), walker.feet().x, walker.feet().z);
    CHECK(wall.clumps() > 1 && !way.points.empty());  // it did break, and there was a way
    return mixed.all;
}

}  // namespace

int main() {
    const std::uint64_t all = play();
    std::println("the world after 240 steps: {:#x}", all);
    CHECK(all == kSame);
}

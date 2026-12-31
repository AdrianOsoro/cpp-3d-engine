// Finding a way where there are no cells: past walls, up stairs and slopes, off an edge, and a walker that really gets to the end of it.
#include "engine/rigid/people/way_map.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tests/rigid_land.hpp"

using namespace engine;
using namespace engine::rigid;
using namespace rigid_land;

namespace {

constexpr float kStep = 1.0f / 60;

float length(const Way& way) {
    float all = 0;
    for (std::size_t i = 1; i < way.points.size(); ++i) {
        const Vec3 leg = way.points[i] - way.points[i - 1];
        all += std::hypot(leg.x, leg.z);
    }
    return all;
}

bool walked(World& world, const Way& way, float pace = 2) {
    Walker walker(way.points.front() + Vec3{0, 0.02f, 0});
    OnTheWay on;
    for (int i = 0; i < 60 * 120 && !on.stuck(); ++i) {
        const WalkerWish wish = wish_along(way, on, walker, pace, kStep);
        if (on.done(way)) {
            const Vec3 off = way.points.back() - walker.feet();
            return std::hypot(off.x, off.z) < 0.3f;
        }
        walker.step(world, wish, kStep);
    }
    const Place at = walker.feet(), to = way.points[std::min(on.next, way.points.size() - 1)];
    std::printf("stuck at %.2f %.2f %.2f on the way to point %zu of %zu, %.2f %.2f %.2f\n", at.x, at.y, at.z, on.next, way.points.size(), to.x, to.y, to.z);
    return false;
}

void round_walls() {
    World world;
    add_land(world, flat);
    WayMap map;
    const Way open = map.find(world, {-8.1, 0, 0.3}, {8.3, 0, 3.1});
    CHECK(open.arrives && open.points.size() <= 3 && length(open) < 17 && walked(world, open));

    block(world, {-0.2f, 0, -40}, {0.2f, 2.5f, 6});
    map.forget({0, 0, -17}, 24);
    const Way round = map.find(world, {-8.1, 0, 0.3}, {8.3, 0, 3.1});
    CHECK(round.arrives && length(round) > 18 && length(round) < 24 && walked(world, round) && walked(world, round, 5));

    block(world, {-0.2f, 0, 6}, {0.2f, 2.5f, 40});  // shut
    map.forget();
    const Way shut = map.find(world, {-8.1, 0, 0.3}, {8.3, 0, 3.1});
    CHECK(!shut.arrives && shut.points.back().x < -0.3 && walked(world, shut));
}

// What somebody can do depends on their size.
void doors_and_ceilings() {
    World world;
    add_land(world, flat);
    block(world, {-0.2f, 0, -40}, {0.2f, 2.5f, -0.6f}), block(world, {-0.2f, 0, 0.6f}, {0.2f, 2.5f, 40});
    block(world, {-0.2f, 1.5f, -0.6f}, {0.2f, 2.5f, 0.6f});  // the door is 1.2 wide and 1.5 high
    WayMap tall, small({.walker = {.radius = 0.25f, .height = 1.2f}});
    CHECK(!tall.find(world, {-4, 0, 0}, {4, 0, 0}).arrives);
    CHECK(small.find(world, {-4, 0, 0}, {4, 0, 0}).arrives);
}

void up_and_down() {
    World world;
    add_land(world, flat);
    for (int i = 0; i < 7; ++i) {
        const float x = static_cast<float>(i) * 0.4f;
        block(world, {x, 0, -1}, {x + 0.4f, static_cast<float>(i + 1) * 0.28f, 1});
    }
    block(world, {2.8f, 0, -3}, {8, 1.96f, 3});
    WayMap map, careful({.farthest_fall = 0}), bold({.fall_costs = 0.1f});
    const Way up = map.find(world, {-5, 0, 2.5}, {6, 1.96, 2});
    CHECK(up.arrives && walked(world, up));
    const Way down = careful.find(world, {7, 1.96, 0}, {10, 0, 0});
    CHECK(down.arrives && length(down) > 15 && walked(world, down));
    const Way off = bold.find(world, {7, 1.96, 0}, {10, 0, 0});
    CHECK(off.arrives && length(off) < 5 && walked(world, off));
    // Above and below are two places, though the net has one point there.
    CHECK(map.find(world, {-5, 0, 2.5}, {-6, 0, 2}).arrives && !map.find(world, {-5, 0, 2.5}, {6, 4, 2}).arrives);
}

void hills() {
    World world;  // a ridge right across, steep but for one saddle at z = 8
    add_land(world, [](float x, float z) { return std::max(0.0f, 4 - std::abs(x) * 2) * (std::abs(z - 8) < 3 ? 0.25f : 1.0f); });
    WayMap map;
    const Way over = map.find(world, {-6, 0, -4}, {6, 0, -4});
    CHECK(over.arrives && walked(world, over));
    CHECK(std::ranges::any_of(over.points, [](const Place& at) { return at.z > 4.5; }));
}

void beginnings_and_ends() {
    World world;
    add_land(world, flat);
    WayMap map;
    CHECK(map.find(world, {0, 9, 0}, {3, 0, 0}).points.empty());
    const Way here = map.find(world, {0.1, 0, 0.1}, {0.15, 0, 0.1});
    CHECK(here.arrives && length(here) < 0.2f);
    // Spread over many calls it is the same way.
    const Way whole = map.find(world, {-9, 0, -9}, {9, 0, 5});
    WayMap other;
    CHECK(other.begin(world, {-9, 0, -9}, {9, 0, 5}));
    int calls = 1;
    for (; other.go_on(world, 3) == SearchEnd::searching; ++calls) {
    }
    CHECK(calls > 5 && other.way(world).points == whole.points && other.way(world).arrives);
    // And what is known costs nothing any more, however many ask.
    const std::size_t known = map.known();
    map.find(world, {-9, 0, -9}, {9, 0, 5});
    CHECK(map.known() == known);
}

// Only what the game calls an obstacle is one.
void only_some_bodies() {
    World world;
    add_land(world, flat);
    Setup crates{.solid = {.half = {0.3f, 1, 40}}, .where = {{0, 1, 0}, {}}};
    crates.layers = 2;
    world.add(crates);
    WayMap all, fixed({.asking = {.layers = 1}});
    CHECK(!all.find(world, {-4, 0, 0}, {4, 0, 0}).arrives && fixed.find(world, {-4, 0, 0}, {4, 0, 0}).arrives);
}

void by_chance() {
    Dice dice;
    int found = 0, arrived = 0, tried = 0;
    const auto between = [&](float low, float high) { return low + (high - low) * static_cast<float>(dice.next(10000)) / 10000; };
    for (int k = 0; k < 30; ++k) {
        World world;
        const float high = between(0, 0.8f);
        add_land(world, [&](float x, float z) { return high * (std::sin(x * 0.7f) + std::cos(z * 0.6f)); }, 60, 0.5f);
        for (int i = 0; i < 40; ++i) {  // turned any way, and half in the ground
            Setup s;
            s.solid.half = {between(0.2f, 1.5f), between(0.1f, 1.5f), between(0.2f, 1.5f)};
            s.where = {Place{between(-11, 11), between(-0.5f, 1), between(-11, 11)}, turn_about({0, 1, 0}, between(-3, 3)) * turn_about({1, 0, 0}, between(-0.4f, 0.4f))};
            s.density = 0;
            world.add(s);
        }
        WayMap map;
        for (int i = 0; i < 8; ++i) {
            const auto somewhere = [&] {
                const float x = between(-10, 10), z = between(-10, 10);
                return Place{x, high * (std::sin(x * 0.7f) + std::cos(z * 0.6f)), z};
            };
            const Place from = somewhere(), to = somewhere();
            const Way way = map.find(world, from, to);
            tried += way.points.empty() ? 0 : 1;
            if (way.arrives) {
                ++found;
                arrived += walked(world, way) ? 1 : 0;
            }
        }
    }
    std::printf("of %d wishes %d had a way, and %d walkers got to the end of it\n", tried, found, arrived);
    CHECK(found > 100 && arrived == found);
}

}  // namespace

int main() {
    round_walls();
    doors_and_ceilings();
    up_and_down();
    hills();
    beginnings_and_ends();
    only_some_bodies();
    by_chance();
}

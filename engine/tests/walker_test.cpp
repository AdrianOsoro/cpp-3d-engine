// Someone who walks: speeds, jumps, stairs, edges, ladders, water, flight, and the same way at any number of frames a second.
#include "engine/physics/walker.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tests/small_world.hpp"

using namespace small_world;

namespace {

constexpr float kStep = 1.0F / 60, kEast = std::numbers::pi_v<float> / 2;

World meadow() {
    World world;
    world.fill({-32, -1, -32}, {31, -1, 31}, stone);
    return world;
}

struct Test {
    Test(World& in, Place from) : ground(in.map, in.table) {
        walker.body.at = spot_of(from);
        walker.yaw = kEast;
    }
    void go(double seconds, const Wishes& wishes) {
        for (int i = 0; i < static_cast<int>(std::lround(seconds * 60)); ++i) {
            step_walker(ground, walker, wishes, {}, {}, kStep);
            CHECK(is_free(ground, walker.body.box()));
            highest = std::max(highest, at().y);
        }
    }
    Place at() const { return place_of(walker.body.at); }
    Ground ground;
    Walker walker;
    double highest = -1000;
};

constexpr Wishes kForward{.forward = 1};

void speeds() {
    World world = meadow();
    world.pack();
    const auto way = [&](Wishes wishes) {
        Test test(world, {-20, 0, 0.5});
        test.go(1, wishes);
        const Place before = test.at();
        test.go(2, wishes);
        return Place{(test.at().x - before.x) / 2, 0, (test.at().z - before.z) / 2};
    };
    CHECK(std::abs(way(kForward).x - 4.3) < 0.01 && std::abs(way(kForward).z) < 0.01);
    CHECK(std::abs(way({.forward = 1, .run = true}).x - 7) < 0.01);
    CHECK(std::abs(way({.forward = 1, .crouch = true}).x - 1.3) < 0.01);
    CHECK(std::abs(way({.forward = 0.5F}).x - 2.15) < 0.01);  // a stick pushed half way
    CHECK(std::abs(way({.right = 1}).z - 4.3) < 0.01);        // looking east, the right hand is south
    const Place across = way({.forward = 1, .right = 1});
    CHECK(std::abs(std::hypot(across.x, across.z) - 4.3) < 0.01);
}

void jumps() {
    World world = meadow();
    world.fill({4, 0, -32}, {5, 0, 31}, stone);  // a cell high
    world.fill({12, 0, -32}, {13, 1, 31}, stone);  // two cells
    world.pack();
    Test up(world, {0.5, 0, 0.5});
    up.go(0.5, {});
    up.go(kStep, {.jump = true});
    up.go(1.5, {});
    CHECK(std::abs(up.highest - Pace{}.jump_height) < 0.03 && up.at().y == 0 && up.walker.body.on_ground);

    Test walks(world, {0.5, 0, 0.5});
    walks.go(4, kForward);
    CHECK(std::abs(walks.at().x - 3.7) < 0.001 && walks.walker.body.blocked);  // too high for a step
    walks.go(4, {.forward = 1, .jump = true});
    CHECK(std::abs(walks.at().x - 11.7) < 0.001);  // over the first wall, not over the second
}

void stairs_and_edges() {
    World world = meadow();
    for (int i = 0; i < 6; ++i) {
        world.fill({5 + i, i, -3}, {5 + i, i, 3}, stairs);
        world.fill({6 + i, i, -3}, {16, i, 3}, stone);
    }
    world.at({-5, 0, 0}) = slab;
    world.pack();
    Test test(world, {0.5, 0, 0.5});
    test.go(3, kForward);
    CHECK(test.at().y == 6 && test.at().x > 11 && test.walker.body.on_ground);
    // Down again, without ever losing the ground.
    test.go(0.5, {});
    for (int i = 0; i < 160; ++i) {
        test.go(kStep, {.forward = -1});
        CHECK(test.walker.body.on_ground);
    }
    CHECK(test.at().y == 0);
    // A slab is walked over, one end to the other.
    test.go(3, {.forward = -1});
    CHECK(test.highest == 6 && test.at().x < -7 && test.at().y == 0);

    // The eyes rise smoothly: never more than a fifth of a metre in a step, though the feet go up by half a metre.
    Test eyes(world, {0.5, 0, 0.5});
    eyes.go(0.5, {});
    double before = eyes.walker.eye().at.y, most = 0;
    for (int i = 0; i < 150; ++i) {
        eyes.go(kStep, kForward);
        most = std::max(most, std::abs(eyes.walker.eye().at.y - before));
        before = eyes.walker.eye().at.y;
    }
    CHECK(eyes.at().y == 6 && most < 0.2);
}

void crouching_keeps_to_edges() {
    World world = meadow();
    world.fill({-4, 0, -4}, {3, 4, 3}, stone);  // a block to stand on, five high
    world.fill({4, 4, -4}, {4, 4, -3}, slab);
    world.pack();
    Test test(world, {0.5, 5, 0.5});
    test.go(14, {.forward = 1, .right = 0.3F, .crouch = true});
    // The body's box may stand over the edge, by all but a hair.
    CHECK(test.at().y == 5 && test.at().x > 4.29 && test.at().x < 4.3 && test.at().z > 4.29 && test.at().z < 4.3);
    test.go(3, {.forward = -1, .crouch = true});
    CHECK(test.at().y == 5 && test.at().x < 1);
    test.go(3, kForward);
    CHECK(test.at().y == 0);  // upright it falls
    // It may still go down half a step.
    Test down(world, {2.5, 5, -3});
    down.go(1.2, {.forward = 1, .crouch = true});
    CHECK(down.at().y == 5);
    down.go(1, {.forward = 1, .crouch = true});
    CHECK(down.at().y == 4.5);
}

void crouches_under_a_roof() {
    World world = meadow();
    world.fill({4, 2, -32}, {12, 2, 31}, stone);
    // Room of two cells minus a slab on the floor: one and a half metres.
    world.fill({4, 0, -32}, {12, 0, 31}, slab);
    world.pack();
    Test test(world, {0.5, 0, 0.5});
    test.go(3, kForward);
    CHECK(test.at().x < 4);  // too low to walk under
    test.go(3, {.forward = 1, .crouch = true});
    CHECK(test.at().x > 5);
    test.go(1, {});
    CHECK(test.walker.crouching);  // no room to stand up
    test.go(8, kForward);
    CHECK(!test.walker.crouching && test.at().x > 13 && test.walker.body.height == Pace{}.height);
}

void ladders() {
    World world = meadow();
    world.fill({5, 0, -3}, {9, 5, 3}, stone);
    world.fill({4, 0, 0}, {4, 5, 0}, ladder);
    world.pack();
    Test test(world, {0.5, 0, 0.5});
    test.go(4, kForward);
    CHECK(test.at().y == 6 && test.at().x > 5);
    // Off the top: on the ladder it sinks slowly, and holds when crouching.
    Test hangs(world, {4.5, 5, 0.5});
    hangs.go(1, {});
    CHECK(hangs.at().y < 3.5 && hangs.at().y > 2);
    const double held = hangs.at().y;
    hangs.go(1, {.crouch = true});
    CHECK(std::abs(hangs.at().y - held) < 0.001);
    hangs.go(3, {});
    CHECK(hangs.at().y == 0);
}

void swims() {
    World world = meadow();
    world.fill({-8, -9, -8}, {8, -1, 8}, stone);
    world.fill({-7, -8, -7}, {7, -1, 7}, water);
    world.pack();
    Test test(world, {-6, 0, 0.5});
    test.go(3, {});
    CHECK(test.at().y < -1.4 && test.at().y > -2);
    const double from = test.at().x;
    test.go(2, kForward);
    CHECK(test.at().x - from < 2 * 3 && test.at().x - from > 2 * 1.5);  // slower than on land
    test.go(2, {.crouch = true});
    CHECK(test.at().y < -5);  // dives
    test.go(8, {.forward = 1, .jump = true});
    CHECK(test.at().y >= 0 && test.at().x > 8);  // and climbs out over the bank
}

void flies() {
    World world = meadow();
    world.fill({20, 0, -32}, {20, 20, 31}, stone);
    world.pack();
    Test test(world, {-20, 0, 0.5});
    test.go(1, {.jump = true, .fly = true});
    CHECK(test.at().y > 10);
    const double height = test.at().y;
    test.go(0.5, {.fly = true});
    const double still = test.at().y;
    test.go(1, {.forward = 1, .fly = true});
    CHECK(still - height < 1.5 && test.at().y - still < 0.02 && test.at().x > -9.5);
    test.go(2, {.forward = 1, .run = true, .fly = true});
    CHECK(std::abs(test.at().x - 19.7) < 0.001);  // walls stop a flyer too
    test.go(3, {});
    CHECK(test.at().y == 0);
}

void same_at_any_frame_rate() {
    World world = meadow();
    world.fill({5, 0, -32}, {5, 0, 31}, stairs);
    world.fill({6, 0, -32}, {12, 0, 31}, stone);
    world.pack();
    const auto walk = [&](auto frame_seconds) {
        Player player({0.5, 0, 0.5});
        player.frame(world.map, world.table, 0, {.turn_right = kEast});
        double passed = 0;
        for (int i = 0; passed < 3.0; ++i) {
            const double seconds = std::min<double>(frame_seconds(i), 3.0 - passed + 1e-9);
            passed += seconds;
            player.frame(world.map, world.table, seconds, {.forward = 1, .jump = passed > 2});
        }
        return player.walker().body.at;
    };
    Dice dice;
    const Spot sixty = walk([](int) { return 1.0 / 60; });
    const auto close = [&](const Spot& other) {
        // The jump may begin a step sooner or later, because that is when the frames told of it.
        return std::abs(sixty[0] - other[0]) <= grains_of(0.12) && std::abs(sixty[1] - other[1]) <= grains_of(0.12);
    };
    CHECK(place_of(sixty).x > 10);
    CHECK(close(walk([](int) { return 1.0 / 30; })) && close(walk([](int) { return 1.0 / 144; })) && close(walk([](int) { return 1.0 / 1000; })));
    CHECK(close(walk([&](int) { return dice.next(40) / 1000.0; })));

    // A jump pressed for one short frame is not lost, and the picture moves in every frame.
    Player player({0.5, 0, 0.5});
    for (int i = 0; i < 100; ++i) {
        player.frame(world.map, world.table, 0.001, {});
    }
    player.frame(world.map, world.table, 0.001, {.jump = true});
    double highest = 0;
    for (int i = 0; i < 500; ++i) {
        player.frame(world.map, world.table, 0.001, {});
        highest = std::max(highest, place_of(player.walker().body.at).y);
    }
    CHECK(highest > 1.2);
    double before = player.eye().at.z, least = 1, most = 0;
    for (int i = 0; i < 1000; ++i) {
        player.frame(world.map, world.table, 0.001, {.forward = 1});
        const double way = before - player.eye().at.z;  // north
        before = player.eye().at.z;
        if (i > 600) {
            least = std::min(least, way);
            most = std::max(most, way);
        }
    }
    CHECK(least > 0.004 && most < 0.0046);  // 4.3 mm in each thousandth of a second
    // A halt of a minute does not make it walk a minute at once.
    const double here = player.eye().at.z;
    player.frame(world.map, world.table, 60, {.forward = 1});
    CHECK(here - player.eye().at.z < 1);
    // Whoever is put elsewhere sees that place at once and nothing on the way there, wherever between two steps the picture lies.
    for (int i = 0; i < 40; ++i) {
        const double z = i % 2 == 0 ? 20.5 : -20.5;
        player.put({0.5, 0, z});
        CHECK(std::abs(player.eye().at.z - z) < 0.001);
        player.frame(world.map, world.table, 0.007, {});
        CHECK(std::abs(player.eye().at.z - z) < 0.001);
    }
}

void looks_about() {
    Walker walker;
    turn(walker, {.turn_right = kEast, .turn_up = 9});
    const Vec3 up = walker.eye().forward();
    CHECK(up.y > 0.999F && up.x > 0);
    turn(walker, {.turn_up = -kEast + 0.001F});
    CHECK(std::abs(walker.eye().forward().x - 1) < 1e-4F);
    for (int i = 0; i < 100000; ++i) {
        turn(walker, {.turn_right = 1});
    }
    CHECK(std::abs(walker.yaw) < 3.2F);
}

void crowd_on_any_number_of_threads() {
    World world = meadow();
    Dice dice;
    for (int i = 0; i < 300; ++i) {
        world.at({static_cast<int>(dice.next(64)) - 32, static_cast<int>(dice.next(3)), static_cast<int>(dice.next(64)) - 32}) = static_cast<CellId>(1 + dice.next(kKinds - 1));
    }
    world.pack();
    std::vector<Spot> first;
    for (const unsigned threads : {1U, 2U, 16U}) {
        Jobs jobs(threads);
        Dice own;
        std::vector<Walker> crowd(1000);
        std::vector<Wishes> wishes(crowd.size());
        for (Walker& walker : crowd) {
            walker.body.at = spot_of({own.next(600) / 10.0 - 30, 5, own.next(600) / 10.0 - 30});
        }
        for (int step = 0; step < 300; ++step) {
            for (std::size_t i = 0; i < crowd.size(); ++i) {
                wishes[i] = {.forward = 1, .turn_right = crowd[i].body.blocked ? 0.3F : 0, .jump = own.next(50) == 0, .crouch = i % 7 == 0};
            }
            step_walkers(jobs, world.map, world.table, crowd, wishes, {}, {}, kStep);
        }
        std::vector<Spot> ends;
        Ground ground(world.map, world.table);
        for (const Walker& walker : crowd) {
            CHECK(is_free(ground, walker.body.box()) && walker.body.at[1] >= 0);
            ends.push_back(walker.body.at);
        }
        first = first.empty() ? ends : first;
        CHECK(ends == first);
    }
}

// What a body remembers of the cells round it only saves time: one that forgets everything before each step goes the same way,
// over stairs, slabs and fences, through water and up ladders, and also when the land changes under its feet.
void memory_changes_nothing() {
    World world;
    Dice dice;
    world.fill({-32, -1, -32}, {31, -1, 31}, stone);
    for (int i = 0; i < 260; ++i) {
        const auto along = [&] { return static_cast<int>(dice.next(62)) - 31; };
        world.at({along(), static_cast<int>(dice.next(3)), along()}) = static_cast<CellId>(1 + dice.next(kKinds - 1));
    }
    world.fill({-31, -1, -31}, {-20, -1, -20}, water);
    world.fill({-32, 0, -32}, {31, 4, -32}, stone);
    world.fill({-32, 0, 31}, {31, 4, 31}, stone);
    world.fill({-32, 0, -32}, {-32, 4, 31}, stone);
    world.fill({31, 0, -32}, {31, 4, 31}, stone);
    world.pack();
    std::size_t knew = 0;
    std::vector<Walker> all(200), forgetful(200);
    for (std::size_t i = 0; i < all.size(); ++i) {
        all[i].body.at = spot_of({static_cast<double>(dice.next(600)) / 10 - 30, 3, static_cast<double>(dice.next(600)) / 10 - 30});
        all[i].yaw = static_cast<float>(dice.next(628)) / 100;
        forgetful[i] = all[i];
    }
    for (int step = 0; step < 1500; ++step) {
        if (step % 100 == 99) {  // a hole in the floor, and a stone somewhere
            for (int i = 0; i < 40; ++i) {
                const int x = static_cast<int>(dice.next(60)) - 30, z = static_cast<int>(dice.next(60)) - 30;
                world.at({x, dice.next(2) == 0 ? -1 : 0, z}) = dice.next(2) == 0 ? CellId{air} : CellId{slab};
            }
            world.fill({-32, -2, -32}, {31, -2, 31}, stone);
            world.pack();
        }
        Ground ground(world.map, world.table);
        for (std::size_t i = 0; i < all.size(); ++i) {
            const Wishes wishes{.forward = 1, .turn_right = all[i].body.blocked ? 0.3F : 0.0F, .jump = dice.next(80) == 0, .crouch = i % 5 == 1, .run = i % 5 == 0};
            forgetful[i].body.around = {};
            for (Walker* const walker : {&all[i], &forgetful[i]}) {
                turn(*walker, wishes);
                step_walker(ground, *walker, wishes, {}, {}, kStep);
            }
            const Body &a = all[i].body, &b = forgetful[i].body;
            CHECK(a.at == b.at && a.velocity.x == b.velocity.x && a.velocity.y == b.velocity.y && a.velocity.z == b.velocity.z);
            CHECK(a.on_ground == b.on_ground && a.blocked == b.blocked && a.stepped == b.stepped && a.in_a_wall == b.in_a_wall && all[i].eyes_behind == forgetful[i].eyes_behind);
            knew += a.around.revision != 0 ? 1U : 0U;
        }
    }
    CHECK(knew > 100'000);  // of 300,000: or it would have tested nothing
}

}  // namespace

int main() {
    speeds();
    jumps();
    stairs_and_edges();
    crouching_keeps_to_edges();
    crouches_under_a_roof();
    ladders();
    swims();
    flies();
    same_at_any_frame_rate();
    looks_about();
    crowd_on_any_number_of_threads();
    memory_changes_nothing();
}

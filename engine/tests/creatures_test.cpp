// Creatures in the store: they walk, nobody passes through anybody, whoever is moved leaves no streak, and all of it is the
// same on any number of threads.
#include "engine/creatures/creatures.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <print>
#include <vector>

#include "engine/base/profiler.hpp"
#include "engine/measure/heap_count.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tests/small_world.hpp"

using namespace small_world;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

bool share_space(const Span3& a, const Span3& b) {
    for (std::size_t i = 0; i < 3; ++i) {
        if (a.low[i] >= b.high[i] || b.low[i] >= a.high[i]) {
            return false;
        }
    }
    return true;
}

Body far_away() {
    Body body;
    body.at = spot_of({0, 1000, 0});
    return body;
}

World yard() {
    World world;
    world.fill({-32, -1, -32}, {31, -1, 31}, stone);
    for (const int edge : {-20, 19}) {
        world.fill({edge, 0, -20}, {edge, 3, 19}, stone);
        world.fill({-20, 0, edge}, {19, 3, edge}, stone);
    }
    world.fill({-3, 0, -3}, {2, 0, 2}, stairs);
    world.fill({8, 0, -10}, {8, 0, 10}, slab);
    world.pack();
    return world;
}

std::vector<Body> bodies_of(Things& things) {
    std::vector<Body> all;
    things.each<const Walker>([&](const Walker& walker) { all.push_back(walker.body); });
    return all;
}
int pairs_in_each_other(const std::vector<Body>& all) {
    int pairs = 0;
    for (std::size_t i = 0; i < all.size(); ++i) {
        for (std::size_t j = i + 1; j < all.size(); ++j) {
            pairs += share_space(all[i].box(), all[j].box()) ? 1 : 0;
        }
    }
    return pairs;
}

constexpr CreatureRules kStay{.farthest = 1e9};

void one_walks() {
    World world = yard();
    Things things;
    Jobs jobs(1);
    Creatures creatures(things, jobs, kStay);
    const Thing one = creatures.make({-10, 0, 12}, 0, 1);
    for (int i = 0; i < 120; ++i) {
        const Place was = things.get<Pose>(one)->at;
        creatures.step(world.map, world.table, far_away());
        const Place before = things.get<Before>(one)->pose.at, now = things.get<Pose>(one)->at;
        CHECK(before.x == was.x && before.z == was.z);
        CHECK(std::hypot(now.x - was.x, now.z - was.z) < 0.03);
        const Place half = between(things.get<Before>(one)->pose, *things.get<Pose>(one), 0.5F).at;
        CHECK(std::abs(half.z - (was.z + now.z) / 2) < 1e-9);
    }
    const Place end = things.get<Pose>(one)->at;
    CHECK(std::hypot(end.x + 10, end.z - 12) > 1.5 && things.get<Walker>(one)->body.on_ground);
}

void no_streak() {
    World world = yard();
    Things things;
    Jobs jobs(1);
    Creatures creatures(things, jobs, kStay);
    const Thing one = creatures.make({-10, 0, 12}, 0, 1);
    creatures.step(world.map, world.table, far_away());
    CHECK(creatures.put(one, {12, 0, -12}));
    for (const float part : {0.0F, 0.5F, 1.0F}) {
        const Place seen = between(things.get<Before>(one)->pose, *things.get<Pose>(one), part).at;
        CHECK(seen.x == 12 && seen.z == -12);
    }
    creatures.step(world.map, world.table, far_away());
    CHECK(std::abs(things.get<Before>(one)->pose.at.x - 12) < 0.001 && std::abs(things.get<Pose>(one)->at.x - 12) < 0.1);
    creatures.remove(one);
    CHECK(!creatures.put(one, {0, 0, 0}) && creatures.size() == 0);
}

// In a passage one cell wide two that walk towards each other can only stop.
void nobody_passes() {
    World world;
    world.fill({-32, -1, -32}, {31, -1, 31}, stone);
    world.fill({-16, 0, -1}, {16, 2, -1}, stone);
    world.fill({-16, 0, 1}, {16, 2, 1}, stone);
    world.pack();
    for (const float speed : {1.4F, 7.0F, 90.0F}) {
        Things things;
        Jobs jobs(1);
        Creatures creatures(things, jobs, {.pace = {.walk = speed}, .farthest = 1e9});
        const Thing west = creatures.make({-6, 0, 0.5}, kPi / 2, 1), east = creatures.make({6, 0, 0.5}, -kPi / 2, 2);
        double closest = 100;
        for (int i = 0; i < 600; ++i) {
            for (const Thing thing : {west, east}) {
                things.set(thing, Head{.dice = 1, .turning = 0});
                things.get<Walker>(thing)->yaw = thing == west ? kPi / 2 : -kPi / 2;
            }
            creatures.step(world.map, world.table, far_away());
            const Body a = things.get<Walker>(west)->body, b = things.get<Walker>(east)->body;
            CHECK(a.at[0] < b.at[0] && !share_space(a.box(), b.box()));
            closest = std::min(closest, place_of(b.at).x - place_of(a.at).x);
        }
        CHECK(closest < 0.7);  // they did meet
    }
}

// A step runs sixty times a second. Once every list has its size it asks for no memory.
void walks_without_the_heap() {
    World world = yard();
    Things things;
    Jobs jobs(1);  // so that all of the work is done, and counted, on this thread
    Creatures creatures(things, jobs, kStay);
    std::uint32_t seed = 1;
    for (int x = -18; x < 18; ++x) {
        for (int z = 5; z < 18; ++z) {
            if (x != 8) {
                creatures.make({x + 0.5, 0, z + 0.5}, static_cast<float>(seed % 6), seed);
                ++seed;
            }
        }
    }
    std::size_t drawn = 0;
    const auto step = [&] {
        creatures.step(world.map, world.table, far_away());
        things.each<const Pose>([&](const Pose&) { ++drawn; });
    };
    for (int i = 0; i < 200; ++i) {
        step();
    }
    heap::Meter meter;
    for (int i = 0; i < 200; ++i) {
        step();
    }
    const heap::Count count = meter.next_frame();
    std::println("{} creatures: {} requests for memory in 200 steps", creatures.size(), count.asked);
    CHECK(drawn == 400 * creatures.size() && count.asked == 0);
}

void crowd_in_a_yard() {
    World world = yard();
    std::vector<Spot> first;
    for (const unsigned threads : {1U, 4U, 16U}) {
        Things things;
        Jobs jobs(threads);
        Creatures creatures(things, jobs, kStay);
        std::uint32_t seed = 1;
        std::vector<Thing> all;
        for (int x = -18; x < 18; ++x) {
            for (int z = -18; z < 18; z += 2) {
                if (x < -4 || x > 9) {
                    all.push_back(creatures.make({x + 0.5, 0, z + 0.5}, static_cast<float>(seed % 6), seed));
                    ++seed;
                }
            }
        }
        const std::vector<Body> start = bodies_of(things);
        CHECK(pairs_in_each_other(start) == 0 && start.size() > 350);
        Ground ground(world.map, world.table);
        for (int i = 0; i < 600; ++i) {
            creatures.step(world.map, world.table, far_away());
            if (i % 10 == 0) {
                const std::vector<Body> now = bodies_of(things);
                CHECK(pairs_in_each_other(now) == 0);
                CHECK(std::ranges::all_of(now, [&](const Body& body) { return is_free(ground, body.box()); }));
            }
        }
        std::vector<Spot> ends;
        std::size_t moved = 0;
        for (std::size_t i = 0; i < all.size(); ++i) {
            const Place from = place_of(start[i].at), to = things.get<Pose>(all[i])->at;
            moved += std::hypot(to.x - from.x, to.z - from.z) > 1 ? 1U : 0U;
            ends.push_back(things.get<Walker>(all[i])->body.at);
        }
        CHECK(moved > start.size() / 2);
        first = first.empty() ? ends : first;
        CHECK(ends == first);
    }
}

// One is put where another stands: they are pushed apart, even if they stand in exactly the same place and nobody wants to walk.
void put_into_each_other() {
    World world = yard();
    Things things;
    Jobs jobs(1);
    Creatures creatures(things, jobs, {.pace = {.walk = 0}, .farthest = 1e9});
    creatures.make({-10, 0, 12}, 0, 1);
    creatures.make({-10, 0, 12}, 0, 2);
    creatures.make({-9.9, 0, 12.2}, 0, 3);
    Body player;
    player.at = spot_of({-14, 0, 12});
    creatures.make({-14.1, 0, 12}, 0, 4);
    for (int i = 0; i < 90; ++i) {
        creatures.step(world.map, world.table, player);
    }
    const std::vector<Body> ends = bodies_of(things);
    CHECK(pairs_in_each_other(ends) == 0);
    CHECK(std::ranges::none_of(ends, [&](const Body& body) { return share_space(body.box(), player.box()); }));
}

// It walks straight at a player who only stands there.
void player_stands_in_the_way() {
    World world = yard();
    Things things;
    Jobs jobs(1);
    Creatures creatures(things, jobs, kStay);
    const Thing one = creatures.make({-10, 0, 12}, 0, 1);
    Body player;
    player.at = spot_of({-10, 0, 8});
    double closest = 100;
    for (int i = 0; i < 400; ++i) {
        things.set(one, Head{});
        things.get<Walker>(one)->yaw = 0;
        creatures.step(world.map, world.table, player);
        const Body body = things.get<Walker>(one)->body;
        CHECK(!share_space(body.box(), player.box()));
        closest = std::min(closest, place_of(body.at).z - 8);
    }
    CHECK(closest < 0.61);
}

void falls_on_a_head() {
    World world = yard();
    Things things;
    Jobs jobs(1);
    Creatures creatures(things, jobs, {.pace = {.walk = 0}, .farthest = 1e9});
    const Thing below = creatures.make({-10, 0, 12}, 0, 1), above = creatures.make({-10.2, 8, 12}, 0, 2);
    for (int i = 0; i < 300; ++i) {
        things.set(above, Head{});
        creatures.step(world.map, world.table, far_away());
    }
    CHECK(things.get<Pose>(below)->at.y < 1.4);
    CHECK(pairs_in_each_other(bodies_of(things)) == 0);
}

struct Land {
    const World& world;
    const CellMap& cells() const { return world.map; }
    const SolidTable& solids() const { return world.table; }
};

// The player runs and flies into them, and they walk against the player.
void player_among_them() {
    World world = yard();
    const Land land{world};
    for (const bool fly : {false, true}) {
        Things things;
        Jobs jobs(1);
        Creatures creatures(things, jobs, kStay);
        for (int i = 0; i < 9; ++i) {
            creatures.make({-14.0 + i, 0, 5}, 0, static_cast<std::uint32_t>(i + 1));  // a row, shoulder to shoulder
        }
        Player player({-10, 0, 12});  // looks north, towards them
        double closest = 100;
        for (int i = 0; i < 400; ++i) {
            player.frame(LandWithCreatures<Land>{land, creatures}, 1.0 / 60, {.forward = 1, .run = true, .fly = fly}, [&](const Walker& walker, const Wishes&) {
                CHECK(pairs_in_each_other(bodies_of(things)) == 0);
                things.each<const Walker>([&](const Walker& other) {
                    CHECK(!share_space(other.body.box(), walker.body.box()));
                    closest = std::min(closest, std::abs(place_of(other.body.at).z - place_of(walker.body.at).z));
                });
                creatures.step(world.map, world.table, walker.body);
                things.each<const Walker>([&](const Walker& other) { CHECK(!share_space(other.body.box(), walker.body.box())); });
            });
        }
        CHECK(closest < 0.65);
    }
}

// So many that they are arranged by several threads at once, which twenty are not; past step 256, where that is done again.
void thousands_on_a_plain() {
    constexpr int kSide = 65;
    static_assert(kSide * kSide > 2 * things_detail::kRowsInAJob);
    World world;
    world.fill({-32, -1, -32}, {31, -1, 31}, stone);
    for (const int edge : {-32, 31}) {
        world.fill({edge, 0, -32}, {edge, 3, 31}, stone);
        world.fill({-32, 0, edge}, {31, 3, edge}, stone);
    }
    world.pack();
    std::vector<std::uint64_t> first;
    for (const unsigned threads : {1U, 4U, 16U}) {
        Things things;
        Jobs jobs(threads);
        Creatures creatures(things, jobs, {.farthest = 1e9});
        for (std::uint32_t i = 0; i < kSide * kSide; ++i) {  // mixed, so that there is something to arrange
            const auto place = static_cast<int>(i * 1009 % (kSide * kSide));
            creatures.make({(place % kSide - kSide / 2) * 0.9, 0, (place / kSide - kSide / 2) * 0.9}, static_cast<float>(i % 6), i + 1);
        }
        std::vector<std::uint64_t> states;
        for (int i = 0; i < 270; ++i) {
            creatures.step(world.map, world.table, far_away());
            states.push_back(creatures.fingerprint());  // in the order of the table
        }
        CHECK(creatures.size() == kSide * kSide);
        first = first.empty() ? states : first;
        CHECK(states == first);
    }
}

void come_and_go() {
    World world = yard();
    std::vector<Spot> first;
    for (const unsigned threads : {1U, 4U, 16U}) {
        Things things;
        Jobs jobs(threads);
        Creatures creatures(things, jobs, {.farthest = 14});
        Body player;
        std::size_t came = 0, most = 0;
        std::vector<Thing> all;
        for (int i = 0; i < 1500; ++i) {
            player.at = spot_of({i < 1000 ? -10.0 : 12.0, 0, 12});
            if (const auto thing = creatures.settle(world.map, world.table, player, 3, 12)) {
                ++came;
                all.push_back(*thing);
                const Place at = things.get<Pose>(*thing)->at;
                const auto cell = [](double metres) { return static_cast<int>(std::floor(metres)); };
                CHECK(world.table.stops(world.at({cell(at.x), cell(at.y - 0.01), cell(at.z)})));
            }
            creatures.step(world.map, world.table, player);
            most = std::max(most, creatures.size());
            CHECK(pairs_in_each_other(bodies_of(things)) == 0);
        }
        CHECK(came > 50 && creatures.size() < came && most > 20);
        // Every handle tells the truth: whoever is alive is near, and the old ones name nobody, even where their place is used again.
        std::size_t alive = 0;
        for (const Thing thing : all) {
            alive += things.alive(thing) ? 1 : 0;
        }
        CHECK(alive == creatures.size());
        std::vector<Spot> ends;
        for (const Body& body : bodies_of(things)) {
            CHECK(std::hypot(place_of(body.at).x - 12, place_of(body.at).z - 12) < 14);
            ends.push_back(body.at);
        }
        first = first.empty() ? ends : first;
        CHECK(ends == first);
    }
}

// Who asks why a frame was slow has to hear of them.
void their_step_is_timed() {
    if (ENGINE_PROFILER == 0) {
        return;
    }
    const World world = yard();
    Things things;
    Jobs jobs(2);
    Creatures creatures(things, jobs, kStay);
    creatures.make({5, 0, 5}, 0, 1);
    creatures.step(world.map, world.table, far_away());
    const auto found = profiler::slowest_within("creatures");
    CHECK(found && found->of > 0);
}

}  // namespace

int main() {
    one_walks();
    walks_without_the_heap();
    no_streak();
    nobody_passes();
    crowd_in_a_yard();
    thousands_on_a_plain();
    put_into_each_other();
    player_stands_in_the_way();
    falls_on_a_head();
    player_among_them();
    come_and_go();
    their_step_is_timed();
    std::println("creatures: all good");
}

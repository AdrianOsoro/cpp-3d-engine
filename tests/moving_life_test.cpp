// Somebody drives and flies over the city, across the borders of regions: there is always traffic and there are people
// about, near them as well as farther off, and nothing pops up before their eyes. It runs in real time, for what takes long
// is getting the next regions ready. Needs the true tiles, like "real_life_test tiles".
#include <algorithm>
#include <array>
#include <atomic>
#include <format>
#include <iterator>
#include <string>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <numbers>
#include <print>
#include <thread>
#include <vector>

#include "check.hpp"
#include "stepped_roads.hpp"
#include "life/life.hpp"
#include "life/real_roads.hpp"
#include "life/traffic.hpp"
#include "real/region.hpp"
#include "real/span.hpp"

namespace {

using Clock = std::chrono::steady_clock;

struct Leg {
    double speed;  // blocks a second
    int seconds;
};

struct Count {
    double sum = 0;
    int least = 1 << 30, looks = 0;
    void add(int n) {
        sum += n;
        least = std::min(least, n);
        ++looks;
    }
    double mean() const { return sum / std::max(1, looks); }
};

struct Trip {
    Spot from;
    double along_x, along_z;
    int jump;                   // steps between two places that the server tells
    std::vector<Leg> legs;
    int vehicles, people;       // never fewer than these within 128 blocks
    double vehicles_near, people_near;  // on average within 48
    int vehicles_at_the_end;    // within 128
};

struct Journey {
    std::vector<double> near;  // vehicles within 48 blocks on average, for each leg
    std::string report;
    bool enough = true;
    int popped_up = 0;
};

// By the clock, so that regions come while they travel; or, with `loaded`, as fast as it goes through regions that are all there.
Journey travel(const std::map<RegionKey, std::unique_ptr<World>>& worlds, const std::shared_ptr<const RealRoads>& roads, const Trip& trip, std::uint64_t seed = 1, const std::vector<RegionKey>& loaded = {}) {
    const Limits limits;
    Life life(seed, limits, roads);
    Answers answers;
    Journey journey;
    for (int waited = 0; !std::ranges::all_of(loaded, [&](const RegionKey& r) { return life.network().has(r); }); ++waited) {
        if (waited > 2000) {
            journey.enough = false;
            journey.report = "the regions do not come\n";
            return journey;
        }
        const RegionKey& r = loaded[static_cast<std::size_t>(waited / 40) % loaded.size()];  // here and there, so that every region is asked for
        answers = {};
        answers.viewers = {{"Early", {(r.first + 0.5) * region_size, 14, (r.second + 0.5) * region_size}, 0, 0}};
        const Orders orders = life.step(answers);
        answers = {};
        answers.grounds.resize(orders.questions.size());
        answers.models.assign(orders.models.size(), true);
        answers.mobs.assign(orders.mobs.size(), true);
        answers.steps.assign(orders.steps.size(), true);
    }
    const double along_x = trip.along_x, along_z = trip.along_z;
    Spot real = trip.from, at = trip.from;  // where they would be, and where the server last put them
    int& popped_up = journey.popped_up;
    int step = 0;
    bool& enough = journey.enough;
    double slowest = 0;
    auto next = Clock::now();
    for (const Leg& leg : trip.legs) {
        Count cars_near, cars, people_near, people;
        for (int i = 0; i < leg.seconds * 10; ++i, ++step) {
            next += std::chrono::milliseconds(100);
            if (loaded.empty()) {
                std::this_thread::sleep_until(next);
            }
            real.x += along_x * leg.speed * 0.1;
            real.z += along_z * leg.speed * 0.1;
            at = step % trip.jump == 0 ? real : at;
            const auto yaw = static_cast<float>(std::atan2(-along_x, along_z) * 180 / std::numbers::pi);
            answers.viewers = {{"Traveller", at, yaw, 0}};
            const auto start = Clock::now();
            const Orders orders = life.step(answers);
            slowest = std::max(slowest, std::chrono::duration<double>(Clock::now() - start).count());
            answers = {};
            for (const GroundQuestion& q : orders.questions) {
                const auto world = worlds.find(region_of(q.x, q.z));
                const auto top = world == worlds.end() ? std::nullopt : surface_near(*world->second, q.x + 0.5, q.y, q.z + 0.5, q.reach, 2);
                answers.grounds.push_back(top ? Ground{GroundKind::ground, static_cast<float>(*top), 0, true, "gray_concrete"} : Ground{});
            }
            answers.models.assign(orders.models.size(), true);
            answers.mobs.assign(orders.mobs.size(), true);
            answers.steps.assign(orders.steps.size(), true);
            // Not in the first seconds, when everything has to come from somewhere.
            if (step > 250) {
                const auto seen = [&](const Spot& p) {
                    const double dx = p.x - at.x, dz = p.z - at.z, away = std::hypot(dx, dz);
                    return away < 55 && (dx * along_x + dz * along_z) / std::max(0.1, away) > 0.36;
                };
                const auto look = [&](const auto& things, std::string_view what) {
                    for (const auto& thing : things) {
                        if (seen(thing.at)) {
                            ++popped_up;
                            std::format_to(std::back_inserter(journey.report), "a {} appeared at {:.0f} {:.0f}, {:.0f} blocks from the player at {:.0f} {:.0f}, step {}\n", what, thing.at.x, thing.at.z, std::hypot(thing.at.x - at.x, thing.at.z - at.z), at.x, at.z, step);
                        }
                    }
                };
                look(orders.models, "model");
                look(orders.mobs, "mob");
            }
            // The first seconds of a leg still show what the one before left, and at the very beginning nothing is there yet.
            if (i < 50 || step < 250 || i % 10 != 0) {
                continue;
            }
            const auto within = [&](const Spot& p, double reach) { return std::hypot(p.x - at.x, p.z - at.z) < reach; };
            int near = 0, far = 0;
            for (const Vehicle& v : life.traffic().vehicles()) {
                const Spot p = life.traffic().bodies(v).vehicle.middle;
                near += within(p, 48) ? 1 : 0;
                far += within(p, 128) ? 1 : 0;
            }
            cars_near.add(near);
            cars.add(far);
            near = far = 0;
            for (const Passerby& w : life.walkers()) {
                near += within(w.pose.at, 48) ? 1 : 0;
                far += within(w.pose.at, 128) ? 1 : 0;
            }
            people_near.add(near);
            people.add(far);
        }
        std::format_to(std::back_inserter(journey.report), "{:4.0f} blocks/s, to {:.0f} {:.0f}: vehicles within 48 blocks {:.1f} (least {}), within 128 {:.1f} (least {}); people within 48 {:.1f} (least {}), within 128 {:.1f} (least {})\n", leg.speed, at.x, at.z, cars_near.mean(), cars_near.least,
                     cars.mean(), cars.least, people_near.mean(), people_near.least, people.mean(), people.least);
        const auto needs = [&](double found, double least, std::string_view what) {
            if (found < least) {
                std::format_to(std::back_inserter(journey.report), "    too few: {} {:.2f}, and it must be {:.2f}\n", what, found, least);
                enough = false;
            }
        };
        needs(cars.least, trip.vehicles, "vehicles within 128, least");
        needs(people.least, trip.people, "people within 128, least");
        journey.near.push_back(cars_near.mean());
        needs(cars_near.mean(), trip.vehicles_near, "vehicles within 48, on average");
        needs(people_near.mean(), trip.people_near, "people within 48, on average");
        if (&leg == &trip.legs.back()) {
            needs(cars.least, trip.vehicles_at_the_end, "vehicles within 128 at the end, least");
        }
    }
    std::format_to(std::back_inserter(journey.report), "{} things appeared in view; slowest step {:.0f} ms\n", popped_up, slowest * 1000);
    return journey;
}

// To and fro along a street for a long time, without waiting for the clock: does anything ever appear before the player's eyes?
void nothing_appears_in_view(const std::map<RegionKey, std::unique_ptr<World>>& worlds, const std::shared_ptr<const RealRoads>& roads) {
    constexpr double kLength = 1000, kAlongX = -0.882, kAlongZ = 0.471;
    constexpr int kSteps = 24000;
    const Spot from{420, 14, -270};
    Life life(3, Limits{}, roads);
    Answers answers;
    double along = 0, way = 1;
    int step = 0, waited = 0, seen = 0, came = 0;
    while (step < kSteps) {
        const bool ready = std::ranges::all_of(std::array<RegionKey, 6>{{{0, -1}, {0, 0}, {-1, -1}, {-1, 0}, {-2, 0}, {-2, -1}}}, [&](const RegionKey& r) { return life.network().has(r); });
        if (!ready) {
            CHECK(++waited < 2000);
            along = waited / 40 % 10 * (kLength / 10);  // here and there, so that every region is asked for
        } else {
            constexpr std::array<double, 3> kSpeeds{5, 10, 28};
            along += way * kSpeeds[static_cast<std::size_t>(step / 1500) % 3] * Life::kStepSeconds;
            way = along > kLength ? -1 : along < 0 ? 1 : way;
            ++step;
        }
        const Spot at{from.x + kAlongX * along, from.y, from.z + kAlongZ * along};
        answers.viewers = {{"Traveller", at, static_cast<float>(std::atan2(-kAlongX * way, kAlongZ * way) * 180 / std::numbers::pi), 0}};
        const Orders orders = life.step(answers);
        answers = {};
        for (const GroundQuestion& q : orders.questions) {
            const auto world = worlds.find(region_of(q.x, q.z));
            const auto top = world == worlds.end() ? std::nullopt : surface_near(*world->second, q.x + 0.5, q.y, q.z + 0.5, q.reach, 2);
            answers.grounds.push_back(top ? Ground{GroundKind::ground, static_cast<float>(*top), 0, true, "gray_concrete"} : Ground{});
        }
        answers.models.assign(orders.models.size(), true);
        answers.mobs.assign(orders.mobs.size(), true);
        answers.steps.assign(orders.steps.size(), true);
        if (step < 250) {
            continue;
        }
        const auto look = [&](const auto& things, std::string_view what) {
            for (const auto& thing : things) {
                const double dx = thing.at.x - at.x, dz = thing.at.z - at.z, away = std::hypot(dx, dz);
                ++came;
                if (away < 55 && (dx * kAlongX + dz * kAlongZ) * way / std::max(0.1, away) > 0.36 && ++seen <= 40) {
                    std::string which;
                    if constexpr (requires { thing.type; }) {
                        which = thing.type;
                    } else {
                        which = life.fleet().models[thing.model].name;
                    }
                    std::println("    a {} ({}) appeared at {:.1f} {:.1f}, {:.1f} blocks before the player at {:.0f} {:.0f}, step {}", what, which, thing.at.x, thing.at.z, away, at.x, at.z, step);
                }
            }
        };
        look(orders.models, "model");
        look(orders.mobs, "mob");
    }
    std::println("{:.0f} minutes to and fro: {} things came, {} of them in view", kSteps * Life::kStepSeconds / 60, came, seen);
    CHECK(seen == 0);
}

void check(const Journey& journey) {
    std::print("{}", journey.report);
    CHECK(journey.enough);
    CHECK(journey.popped_up == 0);
}

// How many vehicles are near on one trip is much a matter of chance: in a street with few cars one trip in six met fewer than 2.
// So that is measured over several; everything else must hold on each of them.
void travel_often(const std::map<RegionKey, std::unique_ptr<World>>& worlds, const std::shared_ptr<const RealRoads>& roads, const Trip& trip, const std::vector<RegionKey>& regions, double vehicles_near) {
    constexpr int kTrips = 8, kAtOnce = 4;
    std::vector<Journey> journeys(kTrips);
    std::atomic<int> next{0};
    {
        std::vector<std::jthread> threads;
        for (int t = 0; t < kAtOnce; ++t) {
            threads.emplace_back([&] {
                for (int i = next++; i < kTrips; i = next++) {
                    journeys[static_cast<std::size_t>(i)] = travel(worlds, roads, trip, static_cast<std::uint64_t>(i) + 1, regions);
                }
            });
        }
    }
    for (const Journey& journey : journeys) {
        check(journey);
    }
    bool enough = true;
    for (std::size_t leg = 0; leg < trip.legs.size(); ++leg) {
        double sum = 0, least = 1e9;
        for (const Journey& journey : journeys) {
            sum += journey.near[leg];
            least = std::min(least, journey.near[leg]);
        }
        std::println("leg {} on {} trips: vehicles within 48 blocks {:.2f} on average, {:.2f} on the emptiest trip", leg + 1, kTrips, sum / kTrips, least);
        enough = enough && sum / kTrips >= vehicles_near;
    }
    CHECK(enough);
}

}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    const char* folder = std::getenv("TILES");
    const std::filesystem::path tiles = folder != nullptr ? std::filesystem::path(folder) : std::filesystem::path(PROJECT_DIR) / "data/tiles";
    const std::vector<RegionKey> route{{0, -1}, {0, 0}, {-1, -1}, {-1, 0}, {-2, 0}, {-2, -1}, {1, -1}, {1, 0}, {-1, -2}, {0, -2}};
    if (!std::ranges::all_of(route, [&](const RegionKey& r) { return RealRoads(tiles).has(r); })) {
        constexpr int kSkipped = 77;  // SKIP_RETURN_CODE in CMakeLists.txt
        std::println("SKIPPED: no true tiles in {}", tiles.string());
        return kSkipped;
    }
    // Somebody passes a region so fast that nobody asks for it again: that must not hold up the regions after it.
    {
        Network network(1, std::make_shared<const RealRoads>(tiles));
        CHECK(!network.prepare(route[0]));
        int waited = 0;
        while (!network.prepare(route[1])) {
            CHECK(++waited < 1200);
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        std::println("a region that was passed by holds up nobody");
    }
    // The ground on which the server would answer.
    std::map<RegionKey, std::unique_ptr<World>> worlds;
    for (const RegionKey& r : route) {
        const real::Tile tile = real::load_tile(tiles, r.first, r.second);
        const real::Span span = real::span_of(tile);
        worlds[r] = std::make_unique<World>(tile.region_x, tile.region_z, span.bottom, span.top);
        real::build_real_region(*worlds[r], tile);
    }
    // Regions that are there from the start are planned once, some at a time; every run through them is the same.
    const auto kept = std::make_shared<const KeptRoads>(tiles);
    {
        std::atomic<std::size_t> next{0};
        std::vector<std::jthread> threads;
        for (int t = 0; t < 3; ++t) {
            threads.emplace_back([&] {
                for (std::size_t i = next++; i < route.size(); i = next++) {
                    kept->keep(route[i]);
                }
            });
        }
    }
    const auto stepped = std::make_shared<const SteppedRoads>(kept, [&](RegionKey r) { return std::ranges::find(route, r) != route.end(); });
    // Down Flinders Street, where there is much to see; and a journey past the railway yards and along the river, in jumps of half a
    // second like those of a player whom the console moves. Between x = 400 and 520 there is no street within 128 blocks, so
    // nobody sees a car there, not even who stands still; but there are people, and cars again at the end.
    const Trip swanston_street{{12, 14, -58}, -0.473, -0.881, 1, {{0, 40}, {5, 25}, {10, 20}, {28, 10}}, 8, 25, 0, 12, 8};  // north; for vehicles near by see below
    const std::array<Trip, 3> by_the_clock{swanston_street,
                                           Trip{{420, 14, -270}, -0.882, 0.471, 1, {{0, 40}, {5, 40}, {10, 40}, {28, 26}, {0, 15}}, 10, 25, 5, 16, 20},
                                           Trip{{11.5, 30, -22.5}, 1, 0, 5, {{0, 40}, {10, 60}, {0, 20}}, 0, 8, 0, 3, 12}};
    // These mostly wait for the clock, so they travel side by side. Each has roads of its own that nobody has planned yet.
    std::array<Journey, 3> journeys;
    {
        std::vector<std::jthread> threads;
        for (std::size_t i = 0; i < journeys.size(); ++i) {
            threads.emplace_back([&, i] { journeys[i] = travel(worlds, std::make_shared<const RealRoads>(tiles), by_the_clock[i]); });
        }
        nothing_appears_in_view(worlds, stepped);
    }
    std::ranges::for_each(journeys, check);
    travel_often(worlds, stepped, swanston_street, {{0, -1}, {0, 0}, {-1, -1}, {-1, 0}, {-1, -2}, {0, -2}}, 2.5);
    std::println("moving_life_test passed");
}

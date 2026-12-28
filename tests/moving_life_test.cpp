// Somebody drives and flies over the city, across the borders of regions: there is always traffic and there are people
// about, near them as well as farther off, and nothing pops up before their eyes. It runs in real time, for what takes long
// is getting the next regions ready. Needs the true tiles, like "real_life_test tiles".
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <numbers>
#include <print>
#include <thread>
#include <vector>

#include "check.hpp"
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

void travel(const std::map<RegionKey, std::unique_ptr<World>>& worlds, const std::filesystem::path& tiles, const Trip& trip) {
    const Limits limits;
    Life life(1, limits, std::make_shared<const RealRoads>(tiles));
    Answers answers;
    const double along_x = trip.along_x, along_z = trip.along_z;
    Spot real = trip.from, at = trip.from;  // where they would be, and where the server last put them
    int popped_up = 0, step = 0;
    bool enough = true;
    double slowest = 0;
    auto next = Clock::now();
    for (const Leg& leg : trip.legs) {
        Count cars_near, cars, people_near, people;
        for (int i = 0; i < leg.seconds * 10; ++i, ++step) {
            next += std::chrono::milliseconds(100);
            std::this_thread::sleep_until(next);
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
                            std::println("a {} appeared at {:.0f} {:.0f}, {:.0f} blocks from the player at {:.0f} {:.0f}, step {}", what, thing.at.x, thing.at.z, std::hypot(thing.at.x - at.x, thing.at.z - at.z), at.x, at.z, step);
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
        std::println("{:4.0f} blocks/s, to {:.0f} {:.0f}: vehicles within 48 blocks {:.1f} (least {}), within 128 {:.1f} (least {}); people within 48 {:.1f} (least {}), within 128 {:.1f} (least {})", leg.speed, at.x, at.z, cars_near.mean(), cars_near.least,
                     cars.mean(), cars.least, people_near.mean(), people_near.least, people.mean(), people.least);
        const auto needs = [&](double found, double least, std::string_view what) {
            if (found < least) {
                std::println("    too few: {} {:.2f}, and it must be {:.2f}", what, found, least);
                enough = false;
            }
        };
        needs(cars.least, trip.vehicles, "vehicles within 128, least");
        needs(people.least, trip.people, "people within 128, least");
        needs(cars_near.mean(), trip.vehicles_near, "vehicles within 48, on average");
        needs(people_near.mean(), trip.people_near, "people within 48, on average");
        if (&leg == &trip.legs.back()) {
            needs(cars.least, trip.vehicles_at_the_end, "vehicles within 128 at the end, least");
        }
    }
    std::println("{} things appeared in view; slowest step {:.0f} ms", popped_up, slowest * 1000);
    CHECK(enough);
    CHECK(popped_up == 0);
}

// To and fro along a street for a long time, without waiting for the clock: does anything ever appear before the player's eyes?
void nothing_appears_in_view(const std::map<RegionKey, std::unique_ptr<World>>& worlds, const std::filesystem::path& tiles) {
    constexpr double kLength = 1000, kAlongX = -0.882, kAlongZ = 0.471;
    constexpr int kSteps = 24000;
    const Spot from{420, 14, -270};
    Life life(3, Limits{}, std::make_shared<const RealRoads>(tiles));
    Answers answers;
    double along = 0, way = 1;
    int step = 0, waited = 0, seen = 0, came = 0;
    while (step < kSteps) {
        const bool ready = std::ranges::all_of(std::array<RegionKey, 6>{{{0, -1}, {0, 0}, {-1, -1}, {-1, 0}, {-2, 0}, {-2, -1}}}, [&](const RegionKey& r) { return life.network().has(r); });
        if (!ready) {
            CHECK(++waited < 12000);
            along = waited / 40 % 10 * (kLength / 10);  // here and there, so that every region is asked for
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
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
                if (away < 55 && (dx * kAlongX + dz * kAlongZ) * way / std::max(0.1, away) > 0.36 && ++seen <= 10) {
                    std::println("    a {} appeared {:.0f} blocks before the player at {:.0f} {:.0f}, step {}", what, away, at.x, at.z, step);
                }
            }
        };
        look(orders.models, "model");
        look(orders.mobs, "mob");
    }
    std::println("{:.0f} minutes to and fro: {} things came, {} of them in view", kSteps * Life::kStepSeconds / 60, came, seen);
    CHECK(seen == 0);
}

}  // namespace

int main() {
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
    nothing_appears_in_view(worlds, tiles);
    // Down Flinders Street, where there is much to see; and a journey past the railway yards and along the river, in jumps of half a
    // second like those of a player whom the console moves. Between x = 400 and 520 there is no street within 128 blocks, so
    // nobody sees a car there, not even who stands still; but there are people, and cars again at the end.
    travel(worlds, tiles, {{12, 14, -58}, -0.473, -0.881, 1, {{0, 40}, {5, 25}, {10, 20}, {28, 10}}, 8, 25, 2, 12, 8});  // Swanston Street north
    travel(worlds, tiles, {{420, 14, -270}, -0.882, 0.471, 1, {{0, 40}, {5, 40}, {10, 40}, {28, 26}, {0, 15}}, 10, 25, 5, 16, 20});
    travel(worlds, tiles, {{11.5, 30, -22.5}, 1, 0, 5, {{0, 40}, {10, 60}, {0, 20}}, 0, 8, 0, 3, 12});
    std::println("moving_life_test passed");
}

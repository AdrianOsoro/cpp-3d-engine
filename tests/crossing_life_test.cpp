// People who cross the streets by Flinders Street Station are never touched by a vehicle that moves: with many seeds, and
// with regions that arrive late, as they do on a busy computer. Nothing here depends on real time. Needs the map's tiles.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <print>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "check.hpp"
#include "life/life.hpp"
#include "life/real_roads.hpp"

namespace {

const std::vector<RegionKey> kRegions{{0, -1}, {0, 0}, {-1, -1}, {-1, 0}};

struct Outcome {
    int looks = 0, crossed = 0, run_over = 0, vehicles = 0;
    int clipped = 0;    // on a crossing, by one that stands: if it sets off just then, somebody is run over
    int close = 0;      // looks at people within 15 blocks of the busiest crossing
    int stuck = 0;      // who stood there for a minute
    int waiting = 0;    // the longest that anybody stood still on a crossing, in steps
};

// The regions are known to the player's server one after the other, each so many steps after the one before.
Outcome watch(const std::shared_ptr<const RealRoads>& roads, std::uint64_t seed, int late, const Spot& at, int steps) {
    Limits limits;
    limits.crowding = 250;  // more people than usual, for it shows only by numbers
    Life life(seed, limits, roads);
    std::map<ThingId, std::pair<Spot, int>> still;
    Answers answers;
    Outcome out;
    int step = 0;
    const auto known = [&](double x, double z) {
        const auto place = std::ranges::find(kRegions, region_of(x, z)) - kRegions.begin();
        return place < std::ssize(kRegions) && step >= late * static_cast<int>(place);
    };
    for (int waited = 0; step < steps;) {
        // First all plans, so that how fast this computer makes them changes nothing.
        const bool ready = std::ranges::all_of(kRegions, [&](const RegionKey& r) { return life.network().has(r); });
        if (!ready) {
            CHECK(++waited < 6000);
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        answers.viewers.clear();
        if (ready) {
            answers.viewers = {{"Watcher", at, 0, 0}};
        } else {
            for (const double ox : {-30, 30}) {
                for (const double oz : {-30, 30}) {
                    answers.viewers.push_back({"Waiting" + std::to_string(ox + 2 * oz), {ox, at.y, oz}, 0, 0});
                }
            }
        }
        const Orders orders = life.step(answers);
        answers = {};
        for (const GroundQuestion& q : orders.questions) {
            answers.grounds.push_back(ready && known(q.x, q.z) ? Ground{GroundKind::ground, static_cast<float>(q.y), 0, true, "gray_concrete"} : Ground{});
        }
        answers.models.assign(orders.models.size(), true);
        answers.mobs.assign(orders.mobs.size(), true);
        answers.steps.assign(orders.steps.size(), true);
        if (!ready) {
            continue;
        }
        ++step;
        out.vehicles = std::max(out.vehicles, static_cast<int>(life.traffic().vehicles().size()));
        std::vector<std::pair<const Vehicle*, Bodies>> vehicles;
        for (const Vehicle& v : life.traffic().vehicles()) {
            vehicles.emplace_back(&v, life.traffic().bodies(v));
        }
        for (const Passerby& w : life.walkers()) {
            const bool crossing = life.walkways().all()[static_cast<std::size_t>(w.way)].crossing;
            const Body me{w.pose.at, w.pose.along_x, w.pose.along_z, 0, 0.4, 0.4};
            ++out.looks;
            out.crossed += crossing ? 1 : 0;
            out.close += std::hypot(w.pose.at.x - 5, w.pose.at.z + 26) < 15 ? 1 : 0;
            auto& [place, since] = still.try_emplace(w.id, w.pose.at, step).first->second;
            if (!crossing || std::hypot(place.x - w.pose.at.x, place.z - w.pose.at.z) > 0.5) {
                place = w.pose.at;
                since = step;
            }
            out.waiting = std::max(out.waiting, step - since);
            if (step - since == 600 && ++out.stuck <= 4) {
                std::println("    {} has stood for a minute at {:.1f} {:.1f}, {:.1f} of {:.1f} along, direction {}, aside {:.2f}, waits for {}, pauses {:.1f}; near by:", w.id, w.pose.at.x, w.pose.at.z, w.along, life.walkways().all()[static_cast<std::size_t>(w.way)].path.length(), w.direction, w.aside, w.waits_for, w.pause);
                for (const auto& [v, its] : vehicles) {
                    const Body& b = its.vehicle;
                    const double dx = w.pose.at.x - b.middle.x, dz = w.pose.at.z - b.middle.z;
                    if (std::hypot(dx, dz) < 14) {
                        std::println("      vehicle {} {:.1f} by {:.1f}, they are {:.2f} before its middle and {:.2f} beside; {:.1f} m/s, waits for {:.0f} s, may cross {}, {:.1f} before the end of lane {}, next turn {}", v->id, b.length, b.width, dx * b.along_x + dz * b.along_z,
                                     dz * b.along_x - dx * b.along_z, v->speed, v->patience, v->may_cross, life.network().lanes()[static_cast<std::size_t>(v->lanes.back())].end - v->front, v->lanes.back(), v->next_turn);
                    }
                }
            }
            for (const auto& [vehicle, its] : vehicles) {
                const Vehicle& v = *vehicle;
                if (std::hypot(its.vehicle.middle.x - w.pose.at.x, its.vehicle.middle.z - w.pose.at.z) > 40) {
                    continue;
                }
                const bool touches = touch(its.vehicle, me) || (its.trailer && touch(*its.trailer, me));
                if (touches && crossing && v.speed <= 0.3 && ++out.clipped <= 6) {
                    std::println("    at {:.1f} s {} at {:.2f} {:.2f} touches vehicle {} that stands ({:.2f} m/s), {:.1f} long; {:.2f} before its middle, {:.2f} beside; direction {}, aside {:.2f}, waited {:.1f}", step * 0.1, w.id, w.pose.at.x, w.pose.at.z, v.id, v.speed, its.vehicle.length,
                                 (w.pose.at.x - its.vehicle.middle.x) * its.vehicle.along_x + (w.pose.at.z - its.vehicle.middle.z) * its.vehicle.along_z, (w.pose.at.z - its.vehicle.middle.z) * its.vehicle.along_x - (w.pose.at.x - its.vehicle.middle.x) * its.vehicle.along_z, w.direction,
                                 w.aside, w.waited);
                }
                if (touches && v.speed > 0.3 && ++out.run_over <= 20) {
                    std::println("    at {:.1f} s {} at {:.1f} {:.1f} is touched by vehicle {} at {:.1f} m/s, {:.1f} long, heading {:.2f} {:.2f}; on a crossing: {}; {:.2f} before its middle, {:.2f} beside", step * 0.1, w.id, w.pose.at.x, w.pose.at.z, v.id, v.speed, its.vehicle.length, its.vehicle.along_x,
                                 its.vehicle.along_z, crossing, (w.pose.at.x - its.vehicle.middle.x) * its.vehicle.along_x + (w.pose.at.z - its.vehicle.middle.z) * its.vehicle.along_z,
                                 (w.pose.at.z - its.vehicle.middle.z) * its.vehicle.along_x - (w.pose.at.x - its.vehicle.middle.x) * its.vehicle.along_z);
                }
            }
        }
    }
    return out;
}

// Around a player who has just arrived everything may appear at once. Somebody arrives by the station again and again, and
// is far away in between, so that all of it is gone. Returns how many came to be on top of somebody, or somebody on top of them.
int arrive(const std::shared_ptr<const RealRoads>& roads, std::uint64_t seed, int arrivals) {
    constexpr int kStay = 90, kAway = 25;
    Limits limits;
    limits.crowding = 250;
    Life life(seed, limits, roads);
    std::set<ThingId> seen;
    Answers answers;
    int placed = 0, on_top = 0;
    for (int step = 0, waited = 0; step < arrivals * (kStay + kAway);) {
        const bool ready = std::ranges::all_of(kRegions, [&](const RegionKey& r) { return life.network().has(r); });
        if (!ready) {
            CHECK(++waited < 6000);
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        answers.viewers.clear();
        const int visit = step / (kStay + kAway);
        if (!ready) {
            for (const double ox : {-30, 30}) {
                for (const double oz : {-30, 30}) {
                    answers.viewers.push_back({"Waiting" + std::to_string(ox + 2 * oz), {ox, 10, oz}, 0, 0});
                }
            }
        } else if (step % (kStay + kAway) < kStay) {
            answers.viewers = {{"Guest" + std::to_string(visit), {8, 10, -35}, 0, 0}};
        }
        const Orders orders = life.step(answers);
        answers = {};
        for (const GroundQuestion& q : orders.questions) {
            answers.grounds.push_back(ready ? Ground{GroundKind::ground, static_cast<float>(q.y), 0, true, "gray_concrete"} : Ground{});
        }
        answers.models.assign(orders.models.size(), true);
        answers.mobs.assign(orders.mobs.size(), true);
        answers.steps.assign(orders.steps.size(), true);
        if (!ready) {
            continue;
        }
        ++step;
        std::set<ThingId> came;
        for (const Vehicle& v : life.traffic().vehicles()) {
            if (seen.insert(v.id).second) {
                came.insert(v.id);
            }
        }
        for (const Passerby& w : life.walkers()) {
            if (seen.insert(w.id).second) {
                came.insert(w.id);
            }
        }
        placed += static_cast<int>(came.size());
        for (const Passerby& w : life.walkers()) {
            const Body me{w.pose.at, w.pose.along_x, w.pose.along_z, 0, 0.4, 0.4};
            for (const Vehicle& v : life.traffic().vehicles()) {
                if (!came.contains(v.id) && !came.contains(w.id)) {
                    continue;
                }
                const Bodies its = life.traffic().bodies(v);
                if ((touch(its.vehicle, me) || (its.trailer && touch(*its.trailer, me))) && ++on_top <= 6) {
                    std::println("    at {:.1f} s {} at {:.1f} {:.1f} and vehicle {} at {:.1f} m/s are in one place; the {} just came", step * 0.1, w.id, w.pose.at.x, w.pose.at.z, v.id, v.speed, came.contains(v.id) ? "vehicle" : "person");
                }
            }
        }
    }
    CHECK(placed > arrivals * 20);
    return on_top;
}

void check_arrivals(const std::shared_ptr<const RealRoads>& roads) {
    constexpr int kArrivals = 40;
    std::vector<int> on_top(4);
    {
        std::vector<std::jthread> threads;
        for (std::size_t i = 0; i < on_top.size(); ++i) {
            threads.emplace_back([&, i] { on_top[i] = arrive(roads, i + 1, kArrivals); });
        }
    }
    const int all = std::ranges::fold_left(on_top, 0, std::plus{});
    std::println("{} arrivals: {} came to be where somebody was already", on_top.size() * kArrivals, all);
    CHECK(all == 0);
}

}  // namespace

// With numbers: the first seed, how many, and how many minutes each.
int main(int argc, char** argv) {
    const char* folder = std::getenv("TILES");
    const std::filesystem::path tiles = folder != nullptr ? std::filesystem::path(folder) : std::filesystem::path(PROJECT_DIR) / "data/tiles";
    const auto roads = std::make_shared<const RealRoads>(tiles);
    if (!std::ranges::all_of(kRegions, [&](const RegionKey& r) { return roads->has(r); })) {
        constexpr int kSkipped = 77;  // SKIP_RETURN_CODE in CMakeLists.txt
        std::println("SKIPPED: no true tiles in {}", tiles.string());
        return kSkipped;
    }
    Outcome all;
    if (argc > 1 && std::string(argv[1]) == "arrive") {  // only that part
        check_arrivals(roads);
        return 0;
    }
    const auto number = [&](int which, int otherwise) { return argc > which ? std::atoi(argv[which]) : otherwise; };
    const int first = number(1, 1), seeds = number(2, 1), minutes = number(3, 15);
    for (int seed = first; seed < first + seeds; ++seed) {
        for (const int late : {0, 170}) {
            const Outcome one = watch(roads, static_cast<std::uint64_t>(seed), late, {8, 10, -35}, minutes * 600);
            std::println("seed {}, regions {:.0f} s after each other: {} looks at people, {} on a crossing, {} close to the busiest; at most {} vehicles; nobody stood on a crossing longer than {:.0f} s; touched by a moving vehicle {} times, on a crossing by a standing one {} times", seed, late * 0.1, one.looks,
                         one.crossed, one.close, one.vehicles, one.waiting * 0.1, one.run_over, one.clipped);
            all.looks += one.looks;
            all.crossed += one.crossed;
            all.close += one.close;
            all.run_over += one.run_over;
            all.clipped += one.clipped;
            all.waiting = std::max(all.waiting, one.waiting);
        }
    }
    std::println("{} looks, {} on a crossing, {} close to the busiest, touched {} times by moving vehicles, {} times by standing ones", all.looks, all.crossed, all.close, all.run_over, all.clipped);
    CHECK(all.crossed > 1000);
    CHECK(all.run_over == 0);
    CHECK(all.clipped == 0);
    // Nor does anybody wait for ever. Behind a queue before a busy junction it can take minutes: 208 s was the most in 16 runs.
    CHECK(all.waiting < 3000);
    check_arrivals(roads);
    std::println("crossing_life_test passed");
}

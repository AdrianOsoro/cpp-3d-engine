// Trains, cars and walkers where streets cross the railway on the level, on the map's own Upfield line: nobody is ever on
// the track where a train passes, the gates are down by then, and nobody waits there for ever. Nothing here depends on how
// fast the computer is. Needs the map's tiles.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <print>
#include <set>
#include <thread>
#include <tuple>
#include <vector>

#include "check.hpp"
#include "life/level_crossings.hpp"
#include "life/life.hpp"
#include "life/real_roads.hpp"
#include "life/real_trains.hpp"

namespace {

struct Outcome {
    int trains = 0, passed = 0, cars_met = 0, cars_crossed = 0, walkers_met = 0, walkers_crossed = 0, gates_up = 0, starts_there = 0;
    double longest_shut = 0, longest_held = 0, longest_wait = 0;
    std::size_t sites = 0;
};

Outcome watch(const std::shared_ptr<const RealRoads>& roads, std::uint64_t seed, const Spot& at, int steps) {
    Limits limits;
    limits.crowding = 250;  // more people than usual, for it shows only by numbers
    Life life(seed, limits, roads);
    const auto* trains = dynamic_cast<const RealTrains*>(life.part("trains"));
    CHECK(trains != nullptr);
    std::set<RegionKey> near;
    for (const double ox : {-120, 0, 120}) {
        for (const double oz : {-120, 0, 120}) {
            const RegionKey r = region_of(at.x + ox, at.z + oz);
            if (roads->has(r)) {
                near.insert(r);
            }
        }
    }
    Outcome out;
    Answers answers;
    std::set<int> known;
    std::set<std::pair<int, std::size_t>> over;
    std::set<ThingId> drove, walked;
    std::map<std::size_t, double> shut;
    std::map<ThingId, std::tuple<int, int, double>> came;  // when, on which lane and how far along it each vehicle appeared
    for (int step = 0, waited = 0; step < steps;) {
        const bool ready = std::ranges::all_of(near, [&](const RegionKey& r) { return life.network().has(r); });
        if (!ready) {
            CHECK(++waited < 12000);
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        trains->wait();
        answers.viewers.clear();
        if (ready) {
            answers.viewers = {{"Watcher", at, 0, 0}};
        } else {
            for (const RegionKey& r : near) {
                answers.viewers.push_back({"Waiting" + std::to_string(r.first) + "," + std::to_string(r.second), {r.first * 512.0 + 256, at.y, r.second * 512.0 + 256}, 0, 0});
            }
        }
        const Orders orders = life.step(answers);
        answers = {};
        for (const GroundQuestion& q : orders.questions) {
            answers.grounds.push_back(ready ? Ground{GroundKind::ground, static_cast<float>(q.y), 0, true, "gray_concrete"} : Ground{});
        }
        answers.models.assign(orders.models.size(), true);
        answers.mobs.assign(orders.mobs.size(), true);
        answers.steps.assign(orders.steps.size(), true);
        const auto& sites = trains->crossings().sites();
        const auto site_of = [&](const Spot& p) {
            return static_cast<std::size_t>(std::ranges::find_if(sites, [&](const LevelCrossings::Site& s) { return std::hypot(p.x - s.at.x, p.z - s.at.z) < s.reach && std::abs(p.y - s.at.y) < 4; }) - sites.begin());
        };
        // From the very first step: a train that came while the regions were still being read has not started where it is seen first.
        for (const Train& t : trains->railway().trains()) {
            if (known.insert(t.number).second) {
                for (const Body& car : trains->railway().cars(t)) {
                    if (site_of(car.middle) < sites.size() && ++out.starts_there <= 3) {
                        std::println("    train {} starts at {:.1f} {:.1f}, on a crossing, step {}, {}", t.number, car.middle.x, car.middle.z, step, ready ? "all read" : "still reading");
                    }
                }
            }
        }
        if (!ready) {
            continue;
        }
        ++step;
        out.sites = std::max(out.sites, sites.size());
        for (std::size_t i = 0; i < sites.size(); ++i) {
            double& since = shut[i];
            since = sites[i].state == LevelCrossings::State::open ? 0 : since + 0.1;
            out.longest_shut = std::max(out.longest_shut, since);
            out.longest_held = std::max(out.longest_held, sites[i].held);
        }
        for (const Vehicle& v : life.traffic().vehicles()) {
            came.try_emplace(v.id, step, v.lanes.back(), v.front);
        }
        for (const Train& t : trains->railway().trains()) {
            out.longest_wait = std::max(out.longest_wait, t.waited);
            for (const Body& car : trains->railway().cars(t)) {
                if (const std::size_t i = site_of(car.middle); i < sites.size()) {
                    over.insert({t.number, i});
                    const bool up = sites[i].lift > 0 || sites[i].state == LevelCrossings::State::open;
                    if (up && ++out.gates_up <= 3) {
                        std::println("    at {:.1f} s train {} at {:.1f} m/s, a car at {:.1f} {:.1f}, is on the crossing at {:.1f} {:.1f} (reach {:.1f}): state {} for {:.1f} s, gates {:.2f}; front {:.1f}, claimed {:.1f}, next stop {:.1f}", step * 0.1, t.number, t.speed, car.middle.x, car.middle.z,
                                     sites[i].at.x, sites[i].at.z, sites[i].reach, static_cast<int>(sites[i].state), sites[i].since, sites[i].lift, t.front, t.claimed, t.stops.empty() ? -1 : t.stops.front().front);
                    }
                }
                for (const Vehicle& v : life.traffic().vehicles()) {
                    const Bodies b = life.traffic().bodies(v);
                    if (std::hypot(b.vehicle.middle.x - car.middle.x, b.vehicle.middle.z - car.middle.z) < 40 && std::abs(b.vehicle.middle.y - car.middle.y) < 4 && (touch(b.vehicle, car) || (b.trailer && touch(*b.trailer, car)))) {
                        if (++out.cars_met <= 5) {
                            const Lane& lane = life.network().lanes()[static_cast<std::size_t>(v.lanes.back())];
                            const auto& [first_step, first_lane, first_front] = came.at(v.id);
                            std::println("    at {:.1f} s vehicle {} at {:.1f} {:.1f}, {:.1f} long at {:.1f} m/s, and train {} at {:.1f} m/s touch; it is {:.1f} along lane {} ({:.1f} to {:.1f}, a turn: {}), its next turn {}, and came at {:.1f} s on lane {} at {:.1f}", step * 0.1, v.id, b.vehicle.middle.x,
                                         b.vehicle.middle.z, b.vehicle.length, v.speed, t.number, t.speed, v.front, v.lanes.back(), lane.begin, lane.end, lane.is_turn(), v.next_turn, first_step * 0.1, first_lane, first_front);
                            for (const LevelCrossings::Site& s : sites) {
                                if (std::hypot(s.at.x - b.vehicle.middle.x, s.at.z - b.vehicle.middle.z) < 60) {
                                    std::print("      crossing at {:.1f} {:.1f} {:.1f}, reach {:.1f}: state {} for {:.1f} s, gates {:.2f}, held {:.1f} by {};", s.at.x, s.at.y, s.at.z, s.reach, static_cast<int>(s.state), s.since, s.lift, s.held, s.by);
                                    for (const LevelCrossings::Piece& p : s.pieces) {
                                        std::print(" {}{}:{:.1f}..{:.1f}", p.walk ? "walk " : "lane ", p.way, p.from, p.to);
                                    }
                                    std::println("");
                                }
                            }
                        }
                    }
                }
                for (const Passerby& w : life.walkers()) {
                    const Body me{w.pose.at, w.pose.along_x, w.pose.along_z, 0, 0.5, 0.5};
                    if (std::abs(me.middle.y - car.middle.y) < 4 && touch(me, car) && ++out.walkers_met <= 5) {
                        std::println("    at {:.1f} s walker {} at {:.1f} {:.1f}, {:.1f} along {}, and train {} touch", step * 0.1, w.id, w.pose.at.x, w.pose.at.z, w.along, w.way, t.number);
                    }
                }
            }
        }
        for (const Vehicle& v : life.traffic().vehicles()) {
            const Spot p = life.traffic().bodies(v).vehicle.middle;
            if (trains->railway().net().to_track(p, 2.5) < 1.5 && site_of(p) < sites.size()) {
                drove.insert(v.id);
            }
        }
        for (const Passerby& w : life.walkers()) {
            if (trains->railway().net().to_track(w.pose.at, 2.5) < 1.5) {
                walked.insert(w.id);
            }
        }
    }
    out.trains = static_cast<int>(known.size());
    out.passed = static_cast<int>(over.size());
    out.cars_crossed = static_cast<int>(drove.size());
    out.walkers_crossed = static_cast<int>(walked.size());
    std::println("    at the end: {}", trains->summary());
    return out;
}

}  // namespace

// With numbers: the first seed, how many, and how many minutes each.
int main(int argc, char** argv) {
    const char* folder = std::getenv("TILES");
    const auto roads = std::make_shared<const RealRoads>(folder != nullptr ? std::filesystem::path(folder) : std::filesystem::path(PROJECT_DIR) / "data/tiles");
    const std::vector<Spot> places{{-1412, 20, -5000}, {-1430, 20, -5340}};  // Dawson Street and Albert Street, Brunswick
    if (!std::ranges::all_of(places, [&](const Spot& p) { return roads->has(region_of(p.x, p.z)); })) {
        constexpr int kSkipped = 77;  // SKIP_RETURN_CODE in CMakeLists.txt
        std::println("SKIPPED: no true tiles");
        return kSkipped;
    }
    if (std::ranges::any_of(places, [&](const Spot& p) { return roads->rails(region_of(p.x, p.z)).tracks.empty(); })) {
        constexpr int kSkipped = 77;
        std::println("SKIPPED: the tiles have no rail heights (.rails); make_rails makes them");
        return kSkipped;
    }
    const auto number = [&](int which, int otherwise) { return argc > which ? std::atoi(argv[which]) : otherwise; };
    const int first = number(1, 1), seeds = number(2, 3), minutes = number(3, 15);
    int met = 0, passed = 0, drove = 0, walked = 0, wrong = 0;
    double held = 0, waited = 0;
    for (int seed = first; seed < first + seeds; ++seed) {
        for (const Spot& place : places) {
            const Outcome o = watch(roads, static_cast<std::uint64_t>(seed), place, minutes * 600);
            std::println("seed {} at {:.0f},{:.0f}: {} crossings, {} trains passed them {} times; {} vehicles and {} walkers crossed; met {} vehicles, {} walkers; gates not down {}, started there {}; shut {:.0f} s at most, somebody in the way {:.0f} s, a train waited {:.0f} s", seed, place.x, place.z,
                         o.sites, o.trains, o.passed, o.cars_crossed, o.walkers_crossed, o.cars_met, o.walkers_met, o.gates_up, o.starts_there, o.longest_shut, o.longest_held, o.longest_wait);
            met += o.cars_met + o.walkers_met;
            wrong += o.gates_up + o.starts_there;
            passed += o.passed;
            drove += o.cars_crossed;
            walked += o.walkers_crossed;
            held = std::max(held, o.longest_held);
            waited = std::max(waited, o.longest_wait);
        }
    }
    CHECK(met == 0);
    CHECK(wrong == 0);
    CHECK(passed > 10 * seeds);
    CHECK(drove > 10 * seeds);
    CHECK(walked > 3 * seeds);
    CHECK(held < 60);
    CHECK(waited < 240);
    std::println("level_crossing_test passed");
}

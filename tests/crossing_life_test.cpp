// People who cross the streets by Flinders Street Station are never touched by a vehicle that moves: with many seeds, and
// with regions that arrive late, as they do on a busy computer. Nothing here depends on real time. Needs the map's tiles.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <print>
#include <format>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "check.hpp"
#include "life/life.hpp"
#include "stepped_roads.hpp"

namespace {

const std::vector<RegionKey> kRegions{{0, -1}, {0, 0}, {-1, -1}, {-1, 0}};

// Between the two tracks before the station. Not on one of them: a tram waits for a player who stands before it, and with it all
// others.
const Spot kWatcher{5.5, 10, -38};

struct Outcome {
    int looks = 0, crossed = 0, run_over = 0, vehicles = 0;
    int clipped = 0;    // on a crossing, by one that stands: if it sets off just then, somebody is run over
    int leaning = 0;    // beside the road: the longest that a vehicle stood where somebody was, in steps
    int close = 0;      // looks at people within 15 blocks of the busiest crossing
    int stuck = 0;      // who stood there for a minute
    int waiting = 0;    // the longest that anybody stood still on a crossing, in steps
    std::uint64_t mark = 0;  // of where everything was at every step
};

// The regions are known to the player's server one after the other, each so many steps after the one before.
Outcome watch(const std::shared_ptr<const RealRoads>& roads, std::uint64_t seed, int late, const Spot& at, int steps) {
    Limits limits;
    limits.crowding = 250;  // more people than usual, for it shows only by numbers
    Life life(seed, limits, roads);
    std::map<ThingId, std::pair<Spot, int>> still;
    std::map<std::pair<ThingId, ThingId>, int> touched_since;
    Answers answers;
    Outcome out;
    int step = 0;
    const auto known = [&](double x, double z) {
        const auto place = std::ranges::find(kRegions, region_of(x, z)) - kRegions.begin();
        return place < std::ssize(kRegions) && step >= late * static_cast<int>(place);
    };
    for (int waited = 0; step < steps;) {
        // First all plans, so that everybody finds the whole network.
        const bool ready = std::ranges::all_of(kRegions, [&](const RegionKey& r) { return life.network().has(r); });
        if (!ready) {
            CHECK(++waited < 6000);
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
        for (const Lane& l : life.network().lanes()) {
            CHECK(step > 1 || std::ranges::none_of(l.path.points, [&](const Spot& p) { return std::hypot(p.x - at.x, p.z - at.z) < 2; }));  // the watcher stands in nobody's way
        }
        std::vector<std::pair<const Vehicle*, Bodies>> vehicles;
        for (const Vehicle& v : life.traffic().vehicles()) {
            CHECK(!life.network().lanes()[static_cast<std::size_t>(v.lanes.back())].closed);
            vehicles.emplace_back(&v, life.traffic().bodies(v));
        }
        for (const Passerby& w : life.walkers()) {
            out.mark = out.mark * 1099511628211U + static_cast<std::uint64_t>(std::llround(w.pose.at.x * 1000)) * 31U + static_cast<std::uint64_t>(std::llround(w.pose.at.z * 1000));
            const bool crossing = life.walkways().all()[static_cast<std::size_t>(w.way)].crossing;
            const Body me{w.pose.at, w.pose.along_x, w.pose.along_z, 0, 0.4, 0.4};
            ++out.looks;
            out.crossed += crossing ? 1 : 0;
            out.close += std::hypot(w.pose.at.x - 5, w.pose.at.z + 26) < 15 ? 1 : 0;
            auto& [place, since] = still.try_emplace(w.id, w.pose.at, step).first->second;
            // Who has crossed and waits at the kerb for the next crossing still belongs to the first one, but stands off the road.
            if (!crossing || w.waits_for >= 0 || std::hypot(place.x - w.pose.at.x, place.z - w.pose.at.z) > 0.5) {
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
                // One moment is allowed: who brakes for somebody may stop right beside them. But then one of them must go.
                if (touches && !crossing && v.speed <= 0.3) {
                    const int began = touched_since.try_emplace({w.id, v.id}, step).first->second;
                    out.leaning = std::max(out.leaning, step - began);
                    if (step - began == 30) {
                        std::println("    at {:.1f} s {} at {:.2f} {:.2f} and vehicle {} ({:.1f} long, lane {}) have stood in one place for three seconds; {:.2f} before its middle, {:.2f} beside; {:.1f} of {:.1f} along {}, direction {}, waits for {}, waited {:.1f}, pauses {:.1f}", step * 0.1, w.id, w.pose.at.x, w.pose.at.z, v.id,
                                     its.vehicle.length, v.lanes.back(), (w.pose.at.x - its.vehicle.middle.x) * its.vehicle.along_x + (w.pose.at.z - its.vehicle.middle.z) * its.vehicle.along_z, (w.pose.at.z - its.vehicle.middle.z) * its.vehicle.along_x - (w.pose.at.x - its.vehicle.middle.x) * its.vehicle.along_z,
                                     w.along, life.walkways().all()[static_cast<std::size_t>(w.way)].path.length(), w.way, w.direction, w.waits_for, w.waited, w.pause);
                    }
                } else {
                    touched_since.erase({w.id, v.id});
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
            answers.viewers = {{"Guest" + std::to_string(visit), kWatcher, 0, 0}};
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

// Regions become known one after the other. A tram must not set off on a track that then turns out to end at something that
// stands on the next piece: it cannot turn round, and would stand there for ever, in the way of all.
void check_tracks_go_on(const std::shared_ptr<const KeptRoads>& kept) {
    constexpr int kArrivals = 3, kSteps = 900, kApart = 300;
    int looked = 0, dead = 0;
    for (int arrival = 0; arrival < kArrivals; ++arrival) {
        std::vector<RegionKey> order{{-1, -1}, {-1, 0}, {0, -1}, {0, 0}};
        std::ranges::rotate(order, order.begin() + arrival);
        int now = 0;
        const auto roads = std::make_shared<const SteppedRoads>(kept, [&](RegionKey r) { return now >= kApart * (std::ranges::find(order, r) - order.begin()); });
        Life life(static_cast<std::uint64_t>(arrival + 1), Limits{}, roads);
        Answers answers;
        std::set<ThingId> told;
        for (int step = 0, since_known = 0; since_known < kSteps; ++step) {
            CHECK(step < 20000);
            now = step;
            const bool known = std::ranges::all_of(kRegions, [&](const RegionKey& r) { return life.network().has(r); });
            since_known += known ? 1 : 0;
            answers.viewers = {{"Guest", kWatcher, 0, 0}};
            const Orders orders = life.step(answers);
            answers = {};
            for (const GroundQuestion& q : orders.questions) {
                answers.grounds.push_back({GroundKind::ground, static_cast<float>(q.y), 0, true, "gray_concrete"});
            }
            answers.models.assign(orders.models.size(), true);
            answers.mobs.assign(orders.mobs.size(), true);
            answers.steps.assign(orders.steps.size(), true);
            for (const Vehicle& v : life.traffic().vehicles()) {
                const Lane& l = life.network().lanes()[static_cast<std::size_t>(v.lanes.back())];
                if (l.way != Way::tram || l.is_turn()) {
                    continue;
                }
                ++looked;
                if (l.leads_nowhere && told.insert(v.id).second) {
                    ++dead;
                    std::println("    arrival {}, {:.1f} s: tram {} is on track {}, which {}", arrival, step * 0.1, v.id, v.lanes.back(), l.closed ? "is closed" : "leads nowhere");
                }
            }
        }
    }
    std::println("{} looks at trams of {} arrivals, {} trams on tracks that end", looked, kArrivals, dead);
    CHECK(looked > 100);
    CHECK(dead == 0);
}

// Where people walk over a lane without being on a crossing, vehicles do not expect them.
void check_paths(const Network& network, const std::vector<Walkway>& ways) {
    constexpr double kHalfABus = 1.27;
    double blocks = 0, over = 0;
    int bad_ways = 0;
    for (std::size_t i = 0; i < ways.size(); ++i) {
        const Walkway& w = ways[i];
        if (w.crossing) {
            continue;
        }
        double here = 0;
        std::string first;
        for (double s = 0; s <= w.path.length(); s += 0.5) {
            const Spot at = w.path.at(s).at;
            blocks += 0.5;
            const bool on_a_lane = std::ranges::any_of(network.stretches(region_of(at.x, at.z)), [&](const Stretch& piece) {
                const Lane& l = network.lanes()[static_cast<std::size_t>(piece.lane)];
                if (l.closed || std::hypot(piece.middle.x - at.x, piece.middle.z - at.z) > 14) {
                    return false;
                }
                for (double t = piece.from; t <= piece.to; t += 0.5) {
                    const Spot p = l.path.at(t).at;
                    if (std::abs(p.y - at.y) < 2.5 && std::hypot(p.x - at.x, p.z - at.z) < kHalfABus) {
                        if (here == 0) {
                            first = std::format("{:.1f} {:.1f}, {:.1f} of {:.1f} along, on {} {}", at.x, at.z, s, w.path.length(), l.way == Way::tram ? "track" : "lane", piece.lane);
                        }
                        return true;
                    }
                }
                return false;
            });
            here += on_a_lane ? 0.5 : 0;
        }
        over += here;
        if (here > 0 && ++bad_ways <= 5) {
            std::println("    way {}{} goes {:.1f} blocks over lanes, from {}", i, w.narrow ? " (narrow)" : "", here, first);
        }
    }
    std::println("{:.0f} blocks of ways that are no crossings, {:.0f} of them over a lane, on {} ways", blocks, over, bad_ways);
}

// Nobody waits to cross where a vehicle has to pass: it would wait for them, and they for it, for ever.
void check_waiting_places(const std::shared_ptr<const RealRoads>& roads) {
    constexpr double kHalfABus = 1.27, kRoomForAPerson = 0.45;  // the room that Traffic leaves beside people on the real map
    Life life(1, Limits{}, roads);
    Answers answers;
    for (int waited = 0; !std::ranges::all_of(kRegions, [&](const RegionKey& r) { return life.network().has(r); }); ++waited) {
        CHECK(waited < 6000);
        answers = {};
        for (const double ox : {-30, 30}) {
            for (const double oz : {-30, 30}) {
                answers.viewers.push_back({"Waiting" + std::to_string(ox + 2 * oz), {ox, 10, oz}, 0, 0});
            }
        }
        life.step(answers);
    }
    const Network& network = life.network();
    const std::vector<Walkway>& ways = life.walkways().all();
    int places = 0, in_the_way = 0, no_room = 0;
    check_paths(network, ways);
    const auto check = [&](std::size_t way, double along, int direction) {
        for (int nth = 0; nth < 5; ++nth) {
            for (const double aside : {-0.42, -0.12}) {
                const std::optional<Spot> place = life.walkways().waiting_place(static_cast<int>(way), along, direction, aside, nth);
                ++places;
                if (!place) {
                    ++no_room;  // so nobody takes that crossing from here
                    continue;
                }
                const Spot at = *place;
                double least = 1e9;
                int nearest = -1;
                for (const Stretch& s : network.stretches(region_of(at.x, at.z))) {
                    const Lane& l = network.lanes()[static_cast<std::size_t>(s.lane)];
                    if (std::hypot(s.middle.x - at.x, s.middle.z - at.z) > 14 || l.closed) {
                        continue;
                    }
                    for (double t = s.from; t <= s.to; t += 0.5) {
                        const Spot p = l.path.at(t).at;
                        if (const double away = std::hypot(p.x - at.x, p.z - at.z); std::abs(p.y - at.y) < 2.5 && away < least) {
                            least = away;
                            nearest = s.lane;
                        }
                    }
                }
                if (least < kHalfABus + kRoomForAPerson && ++in_the_way > 0 && in_the_way <= 12) {
                    std::println("    who waits as number {} at {:.1f} {:.1f}, at {:.1f} of way {}, is {:.2f} from the middle of lane {}, a {}", nth, at.x, at.z, along, way, least, nearest, network.lanes()[static_cast<std::size_t>(nearest)].way == Way::tram ? "track" : "lane");
                }
            }
        }
    };
    const auto crosses = [&](const Walkway::Link& l) { return ways[static_cast<std::size_t>(l.walkway)].crossing; };
    for (std::size_t i = 0; i < ways.size(); ++i) {
        const Walkway& w = ways[i];
        if (std::ranges::any_of(w.from_start, crosses)) {
            check(i, 0, -1);
        }
        if (std::ranges::any_of(w.from_end, crosses)) {
            check(i, w.path.length(), 1);
        }
        for (const Walkway::Branch& b : w.branches) {
            if (crosses(b.onto)) {
                check(i, b.at, 1);
                check(i, b.at, -1);
            }
        }
    }
    std::println("{} places to wait at kerbs, {} of them where a vehicle has to pass; {} times there is no room to wait", places, in_the_way, no_room);
    CHECK(no_room * 20 < places);
    CHECK(places > 100);
    CHECK(in_the_way == 0);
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
    const auto kept = std::make_shared<const KeptRoads>(tiles);
    const auto roads = std::make_shared<const SteppedRoads>(kept);
    if (!std::ranges::all_of(kRegions, [&](const RegionKey& r) { return roads->has(r); })) {
        constexpr int kSkipped = 77;  // SKIP_RETURN_CODE in CMakeLists.txt
        std::println("SKIPPED: no true tiles in {}", tiles.string());
        return kSkipped;
    }
    Outcome all;
    if (argc > 1 && std::string(argv[1]) == "kerbs") {
        check_waiting_places(roads);
        return 0;
    }
    if (argc > 1 && std::string(argv[1]) == "tracks") {
        check_tracks_go_on(kept);
        return 0;
    }
    if (argc > 1 && std::string(argv[1]) == "arrive") {  // only that part
        check_arrivals(roads);
        return 0;
    }
    constexpr int kAWhile = 600;
    CHECK(watch(roads, 1, 170, kWatcher, kAWhile).mark == watch(roads, 1, 170, kWatcher, kAWhile).mark);  // the same every time
    const auto number = [&](int which, int otherwise) { return argc > which ? std::atoi(argv[which]) : otherwise; };
    const int first = number(1, 1), seeds = number(2, 1), minutes = number(3, 15);
    struct Run {
        int seed = 0, late = 0;
        Outcome out;
    };
    std::vector<Run> runs;
    for (int seed = first; seed < first + seeds; ++seed) {
        for (const int late : {0, 170}) {
            runs.push_back({seed, late, {}});
        }
    }
    {
        // Side by side, each a city of its own.
        constexpr std::size_t kThreads = 4;
        std::atomic<std::size_t> next = 0;
        std::vector<std::jthread> threads;
        for (std::size_t i = 0; i < std::min(kThreads, runs.size()); ++i) {
            threads.emplace_back([&] {
                for (std::size_t n = next++; n < runs.size(); n = next++) {
                    runs[n].out = watch(roads, static_cast<std::uint64_t>(runs[n].seed), runs[n].late, kWatcher, minutes * 600);
                }
            });
        }
    }
    for (const auto& [seed, late, one] : runs) {
        std::println("seed {}, regions {:.0f} s after each other: {} looks at people, {} on a crossing, {} close to the busiest; at most {} vehicles; nobody stood on a crossing longer than {:.0f} s; touched by a moving vehicle {} times, on a crossing by a standing one {} times, beside the road by one that stood for at most {:.1f} s; mark {:x}", seed, late * 0.1, one.looks,
                     one.crossed, one.close, one.vehicles, one.waiting * 0.1, one.run_over, one.clipped, one.leaning * 0.1, one.mark);
        all.looks += one.looks;
        all.crossed += one.crossed;
        all.close += one.close;
        all.run_over += one.run_over;
        all.clipped += one.clipped;
        all.leaning = std::max(all.leaning, one.leaning);
        all.waiting = std::max(all.waiting, one.waiting);
    }
    std::println("{} looks, {} on a crossing, {} close to the busiest, touched {} times by moving vehicles, {} times by standing ones", all.looks, all.crossed, all.close, all.run_over, all.clipped);
    CHECK(all.crossed > 1000);
    CHECK(all.run_over == 0);
    CHECK(all.clipped == 0);
    CHECK(all.leaning < 30);
    // Nor does anybody wait for ever. Behind a queue before a busy junction it can take minutes: 208 s was the most in 16 runs.
    CHECK(all.waiting < 3000);
    check_tracks_go_on(kept);
    check_waiting_places(roads);
    check_arrivals(roads);
    std::println("crossing_life_test passed");
}

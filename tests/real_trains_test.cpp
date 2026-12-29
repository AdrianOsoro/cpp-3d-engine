// Trains: never two in one place, nobody stuck, every station served, and nothing comes or goes before a player's eyes.
// Without arguments it checks tracks made by hand. With "tiles" the tracks round Flinders Street Station with many seeds, from
// data/tiles or the folder TILES; with "blocks" that nothing stands in a train's way in the four regions round the station.
// Without those tiles it says that it was skipped.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <print>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "check.hpp"
#include "life/real_trains.hpp"
#include "real/region.hpp"
#include "real/span.hpp"
#include "real/tile.hpp"

namespace {

constexpr double kStep = 0.1;

RailPlan::Track straight(std::int64_t id, std::string name, bool one_way, const std::vector<std::pair<std::int64_t, Spot>>& nodes) {
    RailPlan::Track t;
    t.id = id;
    t.name = std::move(name);
    t.one_way = one_way;
    t.speed = 15;
    for (std::size_t n = 0; n + 1 < nodes.size(); ++n) {
        const Spot &a = nodes[n].second, &b = nodes[n + 1].second;
        const double length = std::hypot(b.x - a.x, b.z - a.z);
        const int pieces = static_cast<int>(std::ceil(length));
        t.length += length;
        for (int i = n == 0 ? 0 : 1; i <= pieces; ++i) {
            const double k = static_cast<double>(i) / pieces;
            t.points.push_back({std::lerp(a.x, b.x, k), std::lerp(a.y, b.y, k), std::lerp(a.z, b.z, k)});
        }
        if (n == 0) {
            t.nodes.emplace_back(0, nodes[n].first);
        }
        t.nodes.emplace_back(static_cast<int>(t.points.size()) - 1, nodes[n + 1].first);
    }
    return t;
}
// Beyond its ends the track goes on where nobody knows it yet.
void open_ends(RailPlan::Track& t) {
    t.points.front().y = t.points.back().y = std::nan("");
}

struct Told {
    double farthest = 0;  // that two trains came into each other, 0: never
    int touches = 0, trains = 0, most_near = 0, popped = 0, back = 0;
    double longest_wait = 0;
    std::set<std::string> served;
};

double nearest_car(const Railway& railway, const Train& t, const Spot& eye) {
    double away = 1e9;
    for (const Body& b : railway.cars(t)) {
        away = std::min(away, std::hypot(b.middle.x - eye.x, b.middle.z - eye.z));
    }
    return away;
}

void run(Railway& railway, const std::vector<Viewer>& viewers, double seconds, Told& told) {
    const auto far = [&](const Spot& p) {
        return std::ranges::all_of(viewers, [&](const Viewer& v) { return std::hypot(p.x - v.at.x, p.z - v.at.z) > Railway::kSeen; });
    };
    std::map<int, std::pair<double, double>> before;  // front, and how near it was
    for (int step = 0; step * kStep < seconds; ++step) {
        railway.step(kStep, viewers, far);
        std::vector<std::pair<int, Body>> bodies;
        std::map<int, std::pair<double, double>> now;
        int near = 0;
        for (const Train& t : railway.trains()) {
            const double away = nearest_car(railway, t, viewers.front().at);
            near += away < 118 ? 1 : 0;
            now[t.number] = {t.front, away};
            told.trains = std::max(told.trains, t.number);
            told.longest_wait = std::max(told.longest_wait, away < Railway::kSeen ? t.waited : 0);
            const auto was = before.find(t.number);
            told.popped += was == before.end() && step > 0 && away < 118 ? 1 : 0;
            told.back += was != before.end() && t.front < was->second.first - 1e-9 ? 1 : 0;
            if (t.doors_open) {
                told.served.insert(t.stops.front().station + " " + t.stops.front().number);
            }
            for (const Body& b : railway.cars(t)) {
                bodies.emplace_back(t.number, b);
            }
        }
        for (const auto& [number, was] : before) {
            told.popped += !now.contains(number) && was.second < 118 ? 1 : 0;
        }
        before = std::move(now);
        told.most_near = std::max(told.most_near, near);
        if (step % 3 == 0) {
            for (std::size_t i = 0; i < bodies.size(); ++i) {
                for (std::size_t k = i + 1; k < bodies.size(); ++k) {
                    const Body &a = bodies[i].second, &b = bodies[k].second;
                    if (bodies[i].first != bodies[k].first && std::abs(a.middle.y - b.middle.y) < 4 && std::hypot(a.middle.x - b.middle.x, a.middle.z - b.middle.z) < 26 && touch(a, b)) {
                        ++told.touches;
                    }
                }
            }
        }
    }
}

// Two lines that cross on the level, a station on each, and a switch where two become one.
void by_hand() {
    RailPlan plan;
    plan.tracks.push_back(straight(1, "west to east", true, {{11, {-900, 5, 0}}, {12, {0, 5, 0}}, {13, {900, 5, 0}}}));
    plan.tracks.push_back(straight(2, "north to south", true, {{21, {0, 5, -900}}, {12, {0, 5, 0}}, {22, {0, 5, 900}}}));
    plan.tracks.push_back(straight(3, "branch", true, {{31, {-890, 5, -80}}, {32, {-300, 5, -40}}, {33, {-100, 5, -14}}, {34, {100, 5, 12}}, {35, {300, 5, 0}}}));
    plan.tracks[0] = straight(1, "west to east", true, {{11, {-900, 5, 0}}, {12, {0, 5, 0}}, {35, {300, 5, 0}}, {13, {900, 5, 0}}});
    for (RailPlan::Track& t : plan.tracks) {
        open_ends(t);
    }
    plan.tracks[2].points.back().y = 5;  // it ends at the switch
    plan.platforms.push_back({1, 420, 580, -1, "West", "1"});
    plan.platforms.push_back({2, 300, 460, 1, "North", "1"});
    for (int seed = 1; seed <= 8; ++seed) {
        Railway railway(static_cast<std::uint64_t>(seed));
        railway.add_region({0, 0}, plan);
        railway.settle();
        CHECK(railway.net().lines().size() == 3);
        for (const auto& legs : railway.net().lines()) {
            const Route route = railway.net().route(legs, 142);
            // Nobody waits on the crossing.
            for (const double halt : route.halts) {
                for (double s = halt - 142; s <= halt; s += 1) {
                    const Spot p = route.path.at(s).at;
                    CHECK(std::hypot(p.x, p.z) > 3);
                }
            }
        }
        Told told;
        run(railway, {{"one", {20, 6, 30}}}, 1500, told);
        CHECK(told.touches == 0);
        CHECK(told.popped == 0);
        CHECK(told.back == 0);
        CHECK(told.trains > 12);
        CHECK(told.most_near <= Railway::kNearOne);
        CHECK(told.longest_wait < 150);
        CHECK(told.served.size() == 2);
    }
    // The same seed gives the same trains.
    Railway a(7), b(7);
    a.add_region({0, 0}, plan);
    b.add_region({0, 0}, plan);
    a.settle();
    b.settle();
    Told one, two;
    run(a, {{"one", {20, 6, 30}}}, 300, one);
    run(b, {{"one", {20, 6, 30}}}, 300, two);
    CHECK(a.trains().size() == b.trains().size());
    for (std::size_t i = 0; i < a.trains().size(); ++i) {
        CHECK(a.trains()[i].front == b.trains()[i].front && a.trains()[i].number == b.trains()[i].number);
    }
    for (const Model& m : train_models()) {
        CHECK(!m.parts.empty() && m.parts.size() <= 10);
        CHECK(std::ranges::all_of(m.parts, [](const ModelPart& p) { return p.length <= 32 && p.width > 0 && p.height > 0 && p.length > 0; }));
    }
    std::println("tracks made by hand: 8 seeds, no touch");
}

std::filesystem::path tiles() {
    const char* folder = std::getenv("TILES");
    return folder != nullptr ? std::filesystem::path(folder) : std::filesystem::path(PROJECT_DIR) / "data/tiles";
}

constexpr int kFromX = -4, kToX = 3, kFromZ = -2, kToZ = 2;

int on_tiles(int seeds) {
    std::map<RegionKey, RailPlan> plans;
    for (int x = kFromX; x <= kToX; ++x) {
        for (int z = kFromZ; z <= kToZ; ++z) {
            if (real::has_tile(tiles(), x, z)) {
                plans[{x, z}] = plan_rails(real::load_tile(tiles(), x, z));
            }
        }
    }
    std::set<std::string> served, wanted;
    int touches = 0, bad = 0;
    for (int seed = 1; seed <= seeds; ++seed) {
        Railway railway(static_cast<std::uint64_t>(seed));
        // Regions arrive one after the other, as they do for a player, and in another order each time.
        std::vector<RegionKey> order;
        for (const auto& [region, plan] : plans) {
            order.push_back(region);
        }
        std::ranges::sort(order, {}, [&](const RegionKey& r) { return hash_at(static_cast<std::uint64_t>(seed), r.first, r.second, 0); });
        for (const RegionKey& region : order) {
            railway.add_region(region, plans.at(region));
        }
        railway.settle();
        // On the platforms of Flinders Street, by the viaduct, at Richmond's side, at Southern Cross.
        const std::vector<Spot> eyes{{-75, 6, 75}, {-500, 8, 260}, {420, 14, -130}, {-1250, 10, 330}};
        const Viewer viewer{"one", eyes[static_cast<std::size_t>(seed) % eyes.size()]};
        Told told;
        run(railway, {viewer}, 1500, told);
        std::println("seed {}: {} lines, {} trains, most near {}, touches {}, popped {}, longest wait near {:.0f} s, {} platforms", seed, railway.net().lines().size(), told.trains, told.most_near, told.touches,
                     told.popped, told.longest_wait, told.served.size());
        touches += told.touches;
        bad += told.popped + told.back + (told.most_near > Railway::kNearOne ? 1 : 0) + (told.longest_wait > 200 ? 1 : 0) + (told.trains < 5 ? 1 : 0);
        served.insert(told.served.begin(), told.served.end());
        for (const auto& legs : railway.net().lines()) {
            for (const RailStop& s : railway.net().route(legs, train_kinds()[0].length()).stops) {
                wanted.insert(s.station + " " + s.number);
            }
        }
    }
    for (const std::string& name : wanted) {
        std::print("{}{}; ", name, served.contains(name) ? "" : " NOT SERVED");
    }
    std::println("");
    CHECK(touches == 0);
    CHECK(bad == 0);
    CHECK(std::ranges::includes(served, wanted));
    return 0;
}

// Tiles without the file of rail heights: there are no tracks for trains then, no stations and no crossings, and no fault.
void without_heights() {
    real::Tile tile;
    constexpr int kSide = region_size + 2 * real::kMargin;
    tile.land.assign(static_cast<std::size_t>(kSide) * kSide, 20);
    real::Way way;
    way.id = 1;
    way.kind = real::WayKind::train;
    way.width = 3;
    for (int x = 0; x <= 500; x += 20) {
        way.points.push_back({static_cast<double>(x), 100});
        way.nodes.push_back(x + 1);
        way.ground.push_back(20);
    }
    tile.ways.push_back(way);
    CHECK(plan_rails(tile).tracks.empty());
    Railway railway(1);
    railway.add_region({0, 0}, plan_rails(tile));
    railway.settle();
    for (int i = 0; i < 600; ++i) {
        railway.step(0.1, {{"Nobody", {250, 21, 105}, 0, 0}}, [](const Spot&) { return true; });
    }
    CHECK(railway.trains().empty());
    CHECK(railway.net().lines().empty());
    // The same track with heights is one.
    tile.ways.front().rail_height.assign(way.points.size(), 21);
    CHECK(plan_rails(tile).tracks.size() == 1);
}

// Drives a train's outline along every line and looks for blocks in it.
int on_blocks() {
    RailNet net;
    for (int x = kFromX; x <= kToX; ++x) {
        for (int z = kFromZ; z <= kToZ; ++z) {
            if (real::has_tile(tiles(), x, z)) {
                net.add_region({x, z}, plan_rails(real::load_tile(tiles(), x, z)));
            }
        }
    }
    std::vector<std::vector<Leg>> none;
    net.settle(none);
    int blocks = 0;
    for (const RegionKey& region : {RegionKey{0, -1}, RegionKey{0, 0}, RegionKey{-1, -1}, RegionKey{-1, 0}}) {
        const real::Tile tile = real::load_tile(tiles(), region.first, region.second);
        const real::Span span = real::span_of(tile);
        World world(region.first, region.second, span.bottom, span.top);
        real::build_real_region(world, tile);
        std::map<std::string, int> by_track;
        std::map<std::tuple<int, int, int>, std::string> found;
        for (const auto& legs : net.lines()) {
            const Route route = net.route(legs, train_kinds()[0].length());
            for (std::size_t i = 0; i < route.path.points.size(); ++i) {
                const Pose p = route.path.at(route.path.travelled[i]);
                for (double side = -1.5; side <= 1.5; side += 0.5) {
                    const int x = static_cast<int>(std::floor(p.at.x - p.along_z * side)), z = static_cast<int>(std::floor(p.at.z + p.along_x * side));
                    if (region_of(p.at.x, p.at.z) != region || region_of(x, z) != region) {
                        continue;
                    }
                    for (int y = static_cast<int>(std::floor(p.at.y + 0.9)); y < p.at.y + 4; ++y) {
                        if (world.inside(x, y, z) && world.get(x, y, z) != air) {
                            found.try_emplace({x, y, z}, world.state(world.get(x, y, z)));
                        }
                    }
                }
            }
        }
        for (const auto& [at, state] : found) {
            ++by_track[state.substr(0, state.find('['))];
        }
        std::print("region {},{}: {} blocks in the way:", region.first, region.second, found.size());
        for (const auto& [state, count] : by_track) {
            std::print(" {} {}", count, state);
        }
        std::println("");
        for (int shown = 0; const auto& [at, state] : found) {
            if (++shown % (static_cast<int>(found.size()) / 12 + 1) == 0) {
                std::println("   {},{},{} {}", std::get<0>(at), std::get<1>(at), std::get<2>(at), state);
            }
        }
        blocks += static_cast<int>(found.size());
    }
    CHECK(blocks == 0);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    const std::string_view what = argc > 1 ? argv[1] : "";
    if (what.empty()) {
        without_heights();
        by_hand();
        return 0;
    }
    if (!real::has_tile(tiles(), 0, 0) || !real::has_tile(tiles(), -1, 0)) {
        std::println("no tiles: skipped");
        return 77;
    }
    if (plan_rails(real::load_tile(tiles(), 0, 0)).tracks.empty()) {
        std::println("SKIPPED: the tiles in {} have no rail heights (.rails); make_rails makes them", tiles().string());
        return 77;
    }
    return what == "blocks" ? on_blocks() : on_tiles(argc > 2 ? std::atoi(argv[2]) : 12);
}

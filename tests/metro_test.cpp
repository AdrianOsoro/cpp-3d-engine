// Modern cities: what every city must have, and that people can walk to all of it.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <print>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "core/block_state.hpp"
#include "metro/houses.hpp"
#include "metro/layout.hpp"
#include "metro/looks.hpp"
#include "metro/metro.hpp"
#include "metro/tower.hpp"
#include "validate/validate.hpp"
#if __has_include("metro/bus_stops.hpp")
#include "metro/bus_stops.hpp"
#endif

using namespace metro;

namespace {

constexpr int kGround = 80;
constexpr std::uint64_t kSeed = 1;

void lay_floor(World& world) { world.box(0, kGround, 0, 80, kGround, 80, world.id("stone")); }

// Returns how many of the places cannot be reached, and prints them.
int unreached(const Walker& walker, const std::vector<Spot>& spots) {
    std::map<std::string, int> lost;
    int count = 0;
    for (const Spot& s : spots) {
        if (!walker.reached(s.x, s.y, s.z)) {
            ++count;
            if (++lost[s.name] <= 3) {
                std::println("cannot reach {} at {} {} {}", s.name, s.x, s.y, s.z);
            }
        }
    }
    return count;
}

void towers_can_be_climbed() {
    for (const Character character : {Character::glass, Character::brick, Character::sandstone, Character::garden}) {
        for (const Outline outline : {Outline::box, Outline::chamfered, Outline::round, Outline::stepped, Outline::ell, Outline::notched, Outline::podium}) {
            const auto world = std::make_unique<World>();
            lay_floor(*world);
            const CityLooks looks = looks_of(*world, character, Climate::mild);
            std::vector<Spot> spots;
            const bool homes = static_cast<int>(outline) % 2 == 0;
            const std::vector<TowerLook>& all = homes ? looks.flats : looks.towers;
            const TowerLook& look = all[static_cast<std::size_t>(outline) % all.size()];
            const Kit kit(*world, {10, 10, 42, 40, Dir::south}, kGround, &spots);
            constexpr int kFloors = 13;
            build_tower(kit, {kFloors, outline, homes ? Inside::flats : Inside::offices, homes, homes, look.crowns[static_cast<std::size_t>(outline) % look.crowns.size()]}, look, Rng(5));
            Walker walker(*world);
            walker.explore_from(26, kGround + 1, 60);
            CHECK(std::ranges::count_if(spots, [](const Spot& s) { return s.name.starts_with("tower floor"); }) == kFloors);
            CHECK(std::ranges::any_of(spots, [](const Spot& s) { return s.name == "roof"; }));
            const int lost = unreached(walker, spots);
            if (lost != 0) {
                std::println("character {}, outline {}", static_cast<int>(character), static_cast<int>(outline));
            }
            CHECK(lost == 0);
        }
    }
}

// Where a tower steps back, the front room can be narrow and its pillars awkwardly placed: try many plots and seeds.
void every_terrace_has_a_way_out() {
    int terraces = 0, lost = 0;
    const auto world = std::make_unique<World>();
    const CityLooks looks = looks_of(*world, Character::brick, Climate::mild);
    for (int width = 27; width <= 41; width += 2) {
        for (int depth = 25; depth <= 41; depth += 4) {
            for (const Outline outline : {Outline::stepped, Outline::podium}) {
                world->box(0, kGround + 1, 0, 80, 287, 80, air);
                lay_floor(*world);
                const auto seed = static_cast<std::uint64_t>(width * 100 + depth);
                const TowerLook& look = looks.towers[seed % looks.towers.size()];
                std::vector<Spot> spots;
                const Kit kit(*world, {10, 10, 9 + width, 9 + depth, Dir::south}, kGround, &spots);
                build_tower(kit, {36, outline, Inside::offices, seed % 3 == 0, false, look.crowns[0]}, look, Rng(seed));
                std::erase_if(spots, [](const Spot& s) { return !s.name.starts_with("tower terrace"); });
                Walker walker(*world);
                walker.explore_from(26, kGround + 1, 60);
                terraces += static_cast<int>(spots.size());
                const int missed = unreached(walker, spots);
                if (missed != 0) {
                    std::println("tower of {} by {}, outline {}", width, depth, static_cast<int>(outline));
                }
                lost += missed;
            }
        }
    }
    CHECK(terraces > 80);
    CHECK(lost == 0);
}

void houses_can_be_walked_through() {
    for (const Character character : {Character::glass, Character::brick, Character::sandstone, Character::garden}) {
        for (const bool mirrored : {false, true}) {
            for (const int width : {14, 17}) {
                const auto world = std::make_unique<World>();
                lay_floor(*world);
                const CityLooks looks = looks_of(*world, character, Climate::mild);
                for (const HouseLook& look : looks.houses) {
                    world->box(0, kGround + 1, 0, 80, kGround + 30, 80, air);
                    std::vector<Spot> spots;
                    build_villa(Kit(*world, {20, 20, 20 + width - 1, 44, Dir::south}, kGround, &spots, mirrored), look, 3);
                    Walker walker(*world);
                    walker.explore_from(5, kGround + 1, 60);
                    CHECK(spots.size() >= 7);
                    CHECK(look.kind != RoofKind::terrace || std::ranges::any_of(spots, [](const Spot& s) { return s.name == "house roof"; }));
                    CHECK(unreached(walker, spots) == 0);
                }
            }
        }
    }
}

// From every lane one can drive to every other, and out of the city by every exit.
void every_lane_leads_on(const StreetPlan& plan) {
    const std::vector<Run> all = runs(plan);
    const std::vector<Lane> every = lanes(plan);
    const auto starts_at = [&](const Lane& l) { const Run& r = all[static_cast<std::size_t>(l.run)]; return l.onwards ? r.from : r.to; };
    const auto ends_at = [&](const Lane& l) { const Run& r = all[static_cast<std::size_t>(l.run)]; return l.onwards ? r.to : r.from; };
    for (const bool forwards : {true, false}) {
        std::vector<bool> seen(every.size());
        std::vector<std::size_t> open;
        for (std::size_t n = 0; n < every.size(); ++n) {
            if ((forwards ? starts_at(every[n]) : ends_at(every[n])) < 0 && open.empty()) {
                open.push_back(n);
                seen[n] = true;
            }
        }
        while (!open.empty()) {
            const Lane& here = every[open.back()];
            open.pop_back();
            const int crossing = forwards ? ends_at(here) : starts_at(here);
            for (std::size_t n = 0; n < every.size(); ++n) {
                if (crossing >= 0 && !seen[n] && every[n].run != here.run && (forwards ? starts_at(every[n]) : ends_at(every[n])) == crossing) {
                    seen[n] = true;
                    open.push_back(n);
                }
            }
        }
        // The other lanes that come in at an exit start outside.
        for (std::size_t n = 0; n < every.size(); ++n) {
            CHECK(seen[n] || (forwards ? starts_at(every[n]) : ends_at(every[n])) < 0);
        }
    }
}

void every_city_has_what_it_needs() {
    for (std::uint64_t seed = 1; seed <= 200; ++seed) {
        const CitySite site{2, 0, 1280, 256, 70, Character::glass};
        std::map<BlockUse, int> count;
        // Other streets go on at each seed; the outermost always do.
        CityExits open;
        Rng rng(seed);
        for (const Dir side : all_dirs) {
            for (int street = 0; street <= kBlocks; ++street) {
                open.at(side, street) = street == 0 || street == kBlocks || rng.chance(0.4);
            }
        }
        const StreetPlan plan = street_plan(site, seed, open);
        every_lane_leads_on(plan);
        const auto blocks = city_blocks(plan);
        // Blocks lie apart, inside the city and off the streets.
        for (const CityBlock& block : blocks) {
            const Plot& p = block.plot;
            CHECK(p.x0 >= 1024 && p.z0 >= 0 && p.x1 < 1024 + region_size && p.z1 < region_size && (block.use == BlockUse::court || (p.width() >= 38 && p.depth() >= 38)));
            for (const CityBlock& other : blocks) {
                CHECK(&other == &block || other.plot.x0 > p.x1 || other.plot.x1 < p.x0 || other.plot.z0 > p.z1 || other.plot.z1 < p.z0);
            }
            for (int t = 0; t < p.width() + p.depth(); ++t) {
                const int x = std::min(p.x0 + t, p.x1) - 1024, z = std::min(p.z0 + t, p.z1);
                CHECK(!plan.north_south_at(x, p.z0).on_street() && !plan.north_south_at(x, p.z1).on_street() && !plan.north_south_at(p.x0 - 1024, z).on_street() && !plan.north_south_at(p.x1 - 1024, z).on_street());
                CHECK(!plan.east_west_at(x, p.z0).on_street() && !plan.east_west_at(x, p.z1).on_street() && !plan.east_west_at(p.x0 - 1024, z).on_street() && !plan.east_west_at(p.x1 - 1024, z).on_street());
            }
        }
        for (const CityBlock& block : blocks) {
            ++count[block.use];
        }
        for (const BlockUse use : {BlockUse::school, BlockUse::mall, BlockUse::car_park, BlockUse::hospital, BlockUse::emergency, BlockUse::fuel, BlockUse::supermarket, BlockUse::station, BlockUse::court, BlockUse::green,
                                   BlockUse::hotel, BlockUse::library, BlockUse::park, BlockUse::plaza, BlockUse::construction, BlockUse::industry, BlockUse::worship, BlockUse::stadium}) {
            CHECK(count[use] >= 1);
        }
        CHECK(count[BlockUse::houses] >= 3 && count[BlockUse::flats] >= 3 && count[BlockUse::towers] >= 3);
        // No bay may lie on a street, or outside its city.
        for (const ParkingBay& bay : parking_bays(plan)) {
            const int x = static_cast<int>(bay.x) - 1024, z = static_cast<int>(bay.z);
            CHECK(x >= 0 && z >= 0 && x < region_size && z < region_size);
            const StreetHere ns = plan.north_south_at(x, z), ew = plan.east_west_at(x, z);
            CHECK((!ns.on_street() && !ew.on_street()) || (bay.width == 2 && (ns.on_road() != ew.on_road())));
        }
    }
}

void lanes_lie_on_asphalt(const World& world, const StreetPlan& plan) {
    const CitySite& site = plan.site;
    const auto state = [&](double x, double z) { return BlockState(world.state(world.get(static_cast<int>(std::floor(x)), site.ground, static_cast<int>(std::floor(z))))).name; };
    for (const Lane& lane : lanes(plan)) {
        for (std::size_t i = 0; i + 1 < lane.path.size(); ++i) {
            const StreetPoint &a = lane.path[i], &b = lane.path[i + 1];
            const double length = std::hypot(b.x - a.x, b.z - a.z);
            for (double step = std::min(0.5, length / 2); step < length; step += 3) {
                const double x = a.x + (b.x - a.x) * step / length, z = a.z + (b.z - a.z) * step / length;
                const std::string name = state(x, z);
                const bool road = name == "gray_concrete" || name == "cyan_terracotta" || name == "white_concrete" || name == "yellow_concrete";
                if (!road) {
                    std::println("a lane runs over {} at {} {}", name, x, z);
                }
                CHECK(road);
                for (int h = 1; h <= 4; ++h) {
                    const BlockId above = world.get(static_cast<int>(std::floor(x)), site.ground + h, static_cast<int>(std::floor(z)));
                    if (above != air) {
                        std::println("{} hangs {} above a lane at {} {}", world.state(above), h, x, z);
                    }
                    CHECK(above == air);
                }
            }
        }
    }
}

// Blocks are placed without physics, so anything loose would only break when a player comes near.
void nothing_is_loose(const World& world, const CitySite& site) {
    std::vector<std::string> names;
    for (const std::string& state : world.palette().states()) {
        names.push_back(BlockState(state).name);
    }
    const auto name = [&](int x, int y, int z) -> const std::string& { return names[world.get(world.x0() + x, y, world.z0() + z)]; };
    int loose = 0;
    for (int y = site.ground - 14; y < 280; ++y) {
        for (int z = 1; z < region_size - 1; ++z) {
            for (int x = 1; x < region_size - 1; ++x) {
                if (world.get(world.x0() + x, y, world.z0() + z) == air) {
                    continue;
                }
                const std::string &block = name(x, y, z), &below = name(x, y - 1, z);
                const bool flower = (block.ends_with("_tulip") && !block.starts_with("potted_")) || block == "poppy" || block == "allium" || block == "dandelion" || block == "short_grass" || block == "cornflower";
                const bool laid = block.ends_with("_carpet") || block == "rail" || block.ends_with("_pressure_plate");
                bool bad = (flower && below != "grass_block" && below != "podzol" && below != "dirt" && below != "coarse_dirt" && below != "moss_block") || (laid && below == "air");
                if (block == "water") {
                    bad = below == "air" || name(x + 1, y, z) == "air" || name(x - 1, y, z) == "air" || name(x, y, z + 1) == "air" || name(x, y, z - 1) == "air";
                }
                if (bad && ++loose <= 5) {
                    std::println("loose: {} on {} at {} {} {}", block, below, x, y, z);
                }
            }
        }
    }
    CHECK(loose == 0);
}

// Shelters are the one thing that may stand on a pavement, where the public transport asks for them.
std::function<bool(int, int)> shelters([[maybe_unused]] const CitySite& site) {
#if __has_include("metro/bus_stops.hpp")
    return [plan = bus_plan(site)](int x, int z) { return at_bus_stop(plan, x, z); };
#else
    return [](int, int) { return false; };
#endif
}

// People, stalls and carts need the whole width: three blocks, with nothing on them below head height. Only the poles of
// the traffic lights stand in the corners. Past a shelter, and past the posts across
// from a T-junction, at least one row stays free.
void pavements_are_clear(const World& world, const StreetPlan& plan) {
    const CitySite& site = plan.site;
    const auto shelter = shelters(site);
    std::set<std::pair<int, int>> posts;
    for (const Crossing& c : crossings(plan)) {
        for (const int sx : {-1, 1}) {
            for (const int sz : {-1, 1}) {
                posts.emplace(static_cast<int>(std::floor(c.x)) + sx * (c.half_x + 1), static_cast<int>(std::floor(c.z)) + sz * (c.half_z + 1));
            }
        }
    }
    int blocked = 0;
    for (const Pavement& p : pavements(plan)) {
        const bool along_x = p.z0 == p.z1;
        for (int t = 0; t < std::abs(p.x1 - p.x0) + std::abs(p.z1 - p.z0); ++t) {
            int free_rows = 0, rows = 0;
            for (int side = -1; side <= 1; ++side) {
                const int x = static_cast<int>(std::floor(along_x ? p.x0 + t : p.x0 + side)), z = static_cast<int>(std::floor(along_x ? p.z0 + side : p.z0 + t));
                if (!world.inside(x, site.ground + 1, z) || plan.north_south_at(x - world.x0(), z - world.z0()).on_street() == plan.east_west_at(x - world.x0(), z - world.z0()).on_street()) {
                    continue;
                }
                ++rows;
                const bool open = world.get(x, site.ground + 1, z) == air && world.get(x, site.ground + 2, z) == air;
                free_rows += open ? 1 : 0;
                if (!open && !shelter(x, z) && !posts.contains({x, z}) && ++blocked <= 5) {
                    std::println("pavement at {} {} holds {} and {}", x, z, world.state(world.get(x, site.ground + 1, z)), world.state(world.get(x, site.ground + 2, z)));
                }
            }
            if (rows == 3 && free_rows == 0 && ++blocked <= 5) {
                std::println("no way along the pavement at {} {}", along_x ? p.x0 + t : p.x0, along_x ? p.z0 : p.z0 + t);
            }
        }
    }
    CHECK(blocked == 0);
}

void people_can_work_here(const std::vector<Spot>& spots) {
    std::map<std::string, int> count;
    for (const Spot& s : spots) {
        ++count[s.name];
    }
    for (const std::string_view place : {"grocer", "bakery", "cafe", "canteen", "clothes", "books", "pharmacy", "supermarket till", "ticket desk", "kiosk", "library desk", "school reception", "hospital reception", "hotel reception", "police reception"}) {
        const int behind = count[std::format("work: {}", place)], before = count[std::format("queue: {}", place)];
        if (behind == 0 || behind != before) {
            std::println("{}: {} places to work, {} to queue", place, behind, before);
        }
        CHECK(behind > 0 && behind == before);
    }
}

void lanes_keep_to_the_kerb_side(const StreetPlan& plan) {
    const std::vector<Run> all = runs(plan);
    for (const Lane& lane : lanes(plan)) {
        const std::vector<StreetPoint>& middle = all[static_cast<std::size_t>(lane.run)].middle;
        CHECK(middle.size() == lane.path.size());
        const StreetPoint &a = lane.path.front(), &b = lane.path[1], &m = lane.onwards ? middle.front() : middle.back();
        const double ax = b.x - a.x, az = b.z - a.z, right = ((m.x - a.x) * az - (m.z - a.z) * ax) / std::hypot(ax, az);
        CHECK(right * kKerbSide > 0.5);
    }
}

// Every road outside that ends at the city's edge ends in the middle of an exit, and nothing else is one.
void roads_meet_the_streets(const Atlas& atlas, const StreetPlan& plan) {
    const std::vector<Exit> all = exits(plan);
    const double x0 = plan.site.region_x * region_size, z0 = plan.site.region_z * region_size;
    int met = 0;
    for (const Dir side : all_dirs) {
        for (const auto& road : atlas.roads(plan.site.region_x + dx(side), plan.site.region_z + dz(side))) {
            if (road->kind != RoadKind::freeway && road->kind != RoadKind::paved) {
                continue;
            }
            for (const RoadPoint& end : {road->points.front(), road->points.back()}) {
                if (end.x < x0 - 1 || end.x > x0 + region_size + 1 || end.z < z0 - 1 || end.z > z0 + region_size + 1) {
                    continue;
                }
                ++met;
                const bool fits = std::ranges::any_of(all, [&](const Exit& e) { return std::hypot(e.x - end.x, e.z - end.z) < 0.6 && std::abs(e.y - 1 - end.height) < 1.01; });
                if (!fits) {
                    std::println("a road ends at {} {} {}, where no street comes out", end.x, end.height, end.z);
                }
                CHECK(fits);
            }
        }
    }
    CHECK(met >= 2);
    CHECK(all.size() == atlas.exits(plan.site.region_x, plan.site.region_z).size());
}

// Every street comes out at the edge as the exit list says, whole and level; any other end is a T-junction.
void every_street_leads_out(const World& world, const StreetPlan& plan) {
    const CitySite& site = plan.site;
    const std::vector<Exit> all = exits(plan);
    const std::vector<Crossing> meetings = crossings(plan);
    for (const Crossing& c : meetings) {
        CHECK(std::ranges::count(c.arms, true) >= 2);  // never an end
    }
    const auto name = [&](int x, int z) { return BlockState(world.state(world.get(x, site.ground, z))).name; };
    for (const Exit& e : all) {
        const bool ns = e.out == Dir::north || e.out == Dir::south;
        // The last blocks inside the region.
        const int x = static_cast<int>(std::floor(e.x - (dx(e.out) > 0 ? 1 : 0))), z = static_cast<int>(std::floor(e.z - (dz(e.out) > 0 ? 1 : 0)));
        CHECK(world.inside(x, site.ground, z) && !world.inside(x + dx(e.out), site.ground, z + dz(e.out)));
        CHECK(e.y == site.ground + 1);
        int bad = 0;
        // From the edge to the outermost crossing.
        for (int in = 0; in < kFirst - kBoulevardKerb; ++in) {
            for (int side = -e.half_kerb; side <= e.half_kerb; ++side) {
                const int px = x - dx(e.out) * in + (ns ? side : 0), pz = z - dz(e.out) * in + (ns ? 0 : side);
                const std::string ground = name(px, pz);
                const bool lawn = ground == "grass_block" || ground == "podzol" || ground == "dirt" || ground == "air" || ground == "water";
                const bool hedge = e.boulevard && side == 0, tree_pit = e.boulevard && std::abs(side) == e.half_road;
                bad += lawn && !hedge && !tree_pit ? 1 : 0;
                const bool roadway = std::abs(side) < e.half_road && !hedge;
                bad += roadway && world.get(px, site.ground + 1, pz) != air ? 1 : 0;
            }
        }
        if (bad != 0) {
            std::println("street {} leaving {} has {} gaps", e.line, ::name_of(e.out), bad);
        }
        CHECK(bad == 0);
    }
    // Each lane begins and ends in the middle of its half of an exit, or at a crossing.
    const std::vector<Run> pieces = runs(plan);
    std::array<int, 4> through{};
    for (const Lane& lane : lanes(plan)) {
        const Run& run = pieces[static_cast<std::size_t>(lane.run)];
        for (const bool start : {true, false}) {
            const StreetPoint& p = start ? lane.path.front() : lane.path.back();
            const int crossing = start == lane.onwards ? run.from : run.to;
            if (crossing < 0) {
                const auto e = std::ranges::find_if(all, [&](const Exit& exit) { return std::hypot(exit.x - p.x, exit.z - p.z) + lane.width / 2 <= exit.road_width() / 2 + 0.01; });
                CHECK(e != all.end() && lane.y == e->y && lane.boulevard == e->boulevard);
                through[0] += start ? 1 : 0;
                through[1] += start ? 0 : 1;
            } else {
                const Crossing& c = meetings[static_cast<std::size_t>(crossing)];
                CHECK(std::hypot(c.x - p.x, c.z - p.z) < kBoulevard + 5);
                CHECK(c.arms[static_cast<std::size_t>(start == lane.onwards ? run.leaves : run.arrives)]);
            }
        }
    }
    CHECK(through[0] == through[1] && through[0] > 0);
    every_lane_leads_on(plan);
}

void bays_are_empty(const World& world, const StreetPlan& plan) {
    int blocked = 0;
    for (const ParkingBay& bay : parking_bays(plan)) {
        const bool along_x = bay.heading == Dir::east || bay.heading == Dir::west;
        const double half_x = (along_x ? bay.length : bay.width) / 2.0, half_z = (along_x ? bay.width : bay.length) / 2.0;
        bool clear = true;
        for (int x = static_cast<int>(std::floor(bay.x - half_x + 0.01)); x < bay.x + half_x - 0.01; ++x) {
            for (int z = static_cast<int>(std::floor(bay.z - half_z + 0.01)); z < bay.z + half_z - 0.01; ++z) {
                for (int h = 0; h < 3; ++h) {
                    if (clear && world.get(x, static_cast<int>(bay.y) + h, z) != air) {
                        std::println("bay {} at {} {} {} holds {}", static_cast<int>(bay.kind), x, bay.y + h, z, world.state(world.get(x, static_cast<int>(bay.y) + h, z)));
                        clear = false;
                    }
                }
                clear = clear && world.get(x, static_cast<int>(bay.y) - 1, z) != air;
            }
        }
        blocked += clear ? 0 : 1;
    }
    CHECK(blocked == 0);
}

void whole_cities_can_be_walked() {
    std::set<std::string> known;
    std::ifstream colours(std::string(PROJECT_DIR) + "/config/block_colours.txt");
    for (std::string line; std::getline(colours, line);) {
        known.insert(line.substr(0, line.find(' ')));
    }
    const Atlas atlas(kSeed);
    std::set<Character> seen;
    int total = 0;
    for (const auto& [region_x, region_z] : {std::pair{2, 0}, std::pair{-2, 4}, std::pair{0, 2}, std::pair{2, 2}, std::pair{-2, 2}, std::pair{4, 0}, std::pair{0, -2}, std::pair{2, -2}}) {
        const auto site = atlas.city(region_x, region_z);
        if (!site || !seen.insert(site->character).second) {
            continue;
        }
        const auto world = std::make_unique<World>(region_x, region_z);
        std::vector<Spot> spots;
        generate_metro(*world, atlas, &spots);
        const StreetPlan plan = street_plan(atlas, *site);
        for (const std::string& state : world->palette().states()) {
            const std::string name = BlockState(state).name;
            if (name != "air" && !known.contains(name)) {
                std::println("no such block: {}", name);
                CHECK(false);
            }
        }
        Walker walker(*world);
        walker.explore_from(world->x0() + 128 + kKerb, site->ground + 1, world->z0() + 100);
        const int lost = unreached(walker, spots);
        std::println("city {},{} (character {}): {} places, {} out of reach", region_x, region_z, static_cast<int>(site->character), spots.size(), lost);
        total += lost;
        people_can_work_here(spots);
        pavements_are_clear(*world, plan);
        nothing_is_loose(*world, *site);
        lanes_keep_to_the_kerb_side(plan);
        every_street_leads_out(*world, plan);
        roads_meet_the_streets(atlas, plan);
        lanes_lie_on_asphalt(*world, plan);
        bays_are_empty(*world, plan);
    }
    CHECK(total == 0);
    CHECK(seen.size() == 4);
}

}  // namespace

int main() {
    every_city_has_what_it_needs();
    towers_can_be_climbed();
    every_terrace_has_a_way_out();
    houses_can_be_walked_through();
    whole_cities_can_be_walked();
}

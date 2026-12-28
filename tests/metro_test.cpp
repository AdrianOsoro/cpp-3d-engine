// Modern cities: what every city must have, and that people can walk to all of it.
#include <algorithm>
#include <array>
#include <format>
#include <fstream>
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

void every_city_has_what_it_needs() {
    for (std::uint64_t seed = 1; seed <= 200; ++seed) {
        const CitySite site{2, 0, 1280, 256, 70, Character::glass};
        std::map<BlockUse, int> count;
        const auto blocks = city_blocks(site, seed);
        for (const CityBlock& block : blocks) {
            ++count[block.use];
        }
        for (const BlockUse use : {BlockUse::school, BlockUse::mall, BlockUse::car_park, BlockUse::hospital, BlockUse::emergency, BlockUse::fuel, BlockUse::supermarket, BlockUse::station,
                                   BlockUse::hotel, BlockUse::library, BlockUse::park, BlockUse::plaza, BlockUse::construction, BlockUse::industry, BlockUse::worship, BlockUse::stadium}) {
            CHECK(count[use] >= 1);
        }
        CHECK(count[BlockUse::houses] >= 3 && count[BlockUse::flats] >= 3 && count[BlockUse::towers] >= 3);
        // No bay may lie on a street, or outside its city.
        for (const ParkingBay& bay : parking_bays(site, seed)) {
            const int x = static_cast<int>(bay.x) - 1024, z = static_cast<int>(bay.z);
            CHECK(x >= 0 && z >= 0 && x < region_size && z < region_size);
            CHECK(!street_at(x, z).on_street() && !street_at(z, x).on_street());
        }
    }
}

void lanes_lie_on_asphalt(const World& world, const CitySite& site) {
    const auto state = [&](double x, double z) { return BlockState(world.state(world.get(static_cast<int>(std::floor(x)), site.ground, static_cast<int>(std::floor(z))))).name; };
    for (const Lane& lane : lanes(site)) {
        // The street's middle lies on the other side than the kerb.
        const double length = std::hypot(lane.x1 - lane.x0, lane.z1 - lane.z0), ax = (lane.x1 - lane.x0) / length, az = (lane.z1 - lane.z0) / length;
        const bool north_south = std::abs(az) > 0.5;
        const double across = north_south ? lane.x0 - world.x0() : lane.z0 - world.z0();
        double middle = 1000;
        for (const StreetLine& s : street_lines()) {
            middle = std::abs(s.line + 0.5 - across) < std::abs(middle - across) ? s.line + 0.5 : middle;
        }
        const double to_middle = north_south ? -(middle - across) * az : (middle - across) * ax;  // to the right
        CHECK(to_middle * kKerbSide < 0);
        for (int step = 0; step < region_size; step += 3) {
            const double t = step / static_cast<double>(region_size), x = lane.x0 + (lane.x1 - lane.x0) * t, z = lane.z0 + (lane.z1 - lane.z0) * t;
            const std::string name = state(x, z);
            CHECK(name == "gray_concrete" || name == "cyan_terracotta" || name == "white_concrete" || name == "yellow_concrete");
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

// People, stalls and carts need the whole width: three blocks, with nothing on them below head height. Only the poles of
// the traffic lights stand in the corners.
void pavements_are_clear(const World& world, const CitySite& site) {
    int blocked = 0;
    for (const Pavement& p : pavements(site)) {
        const bool along_x = p.z0 == p.z1;
        for (int t = 0; t < region_size; ++t) {
            for (int side = -1; side <= 1; ++side) {
                const int x = static_cast<int>(std::floor(along_x ? p.x0 + t : p.x0 + side)), z = static_cast<int>(std::floor(along_x ? p.z0 + side : p.z0 + t));
                if (!world.inside(x, site.ground + 1, z) || street_at(x - world.x0(), z - world.z0()).on_street() == street_at(z - world.z0(), x - world.x0()).on_street()) {
                    continue;
                }
                for (int h = 1; h <= 2; ++h) {
                    if (world.get(x, site.ground + h, z) != air && ++blocked <= 5) {
                        std::println("pavement at {} {} holds {}", x, z, world.state(world.get(x, site.ground + h, z)));
                    }
                }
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

void bays_are_empty(const World& world, const CitySite& site, std::uint64_t seed) {
    int blocked = 0;
    for (const ParkingBay& bay : parking_bays(site, seed)) {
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
    for (const auto& [region_x, region_z] : {std::pair{2, 0}, std::pair{-2, 0}, std::pair{0, 2}, std::pair{2, 2}, std::pair{-2, 2}, std::pair{4, 0}, std::pair{0, -2}, std::pair{2, -2}}) {
        const auto site = atlas.city(region_x, region_z);
        if (!site || !seen.insert(site->character).second) {
            continue;
        }
        const auto world = std::make_unique<World>(region_x, region_z);
        std::vector<Spot> spots;
        generate_metro(*world, atlas, &spots);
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
        pavements_are_clear(*world, *site);
        nothing_is_loose(*world, *site);
        lanes_lie_on_asphalt(*world, *site);
        bays_are_empty(*world, *site, atlas.seed());
    }
    CHECK(total == 0);
    CHECK(seen.size() == 4);
}

}  // namespace

int main() {
    every_city_has_what_it_needs();
    towers_can_be_climbed();
    houses_can_be_walked_through();
    whole_cities_can_be_walked();
}

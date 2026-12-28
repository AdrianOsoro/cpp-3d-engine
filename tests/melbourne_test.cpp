// Melbourne: its streets make one network without dead ends, and people can walk to every place in it.
#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <memory>
#include <print>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "core/block_state.hpp"
#include "melbourne/melbourne.hpp"
#include "melbourne/plan.hpp"
#include "validate/validate.hpp"

using namespace melbourne;

namespace {

constexpr int kEdge = region_size - 1;

void no_street_just_ends() {
    std::set<std::pair<int, int>> met;
    for (const Crossing& c : crossings()) {
        met.emplace(c.x, c.z);
        CHECK(std::ranges::count_if(c.arms(), [](const Street* arm) { return arm != nullptr; }) >= 2);
    }
    for (const Street& s : streets()) {
        for (const int end : {s.from, s.to}) {
            const auto continues = [&](const Street& other) { return &other != &s && other.north_south == s.north_south && other.line == s.line && (other.from == end || other.to == end); };
            const bool fine = end == 0 || end == kEdge || met.contains(s.north_south ? std::pair{s.line, end} : std::pair{end, s.line}) || std::ranges::any_of(streets(), continues);
            if (!fine) {
                std::println("{} just ends at {}", s.name, end);
            }
            CHECK(fine);
        }
    }
}

// Roads outside can take up one freeway and at most two other roads on each side.
void main_roads_lead_out() {
    std::map<Dir, std::set<int>> lines;
    for (const Exit& e : exits()) {
        CHECK(e.height == street_level && e.half_road == half_road(e.kind));
        CHECK(lines[e.out].insert(dx(e.out) != 0 ? e.z : e.x).second);
    }
    for (const Dir side : all_dirs) {
        CHECK(lines[side].size() <= 3);
        CHECK(lines[side].contains(freeway_gate(side)) && lines[side].contains(country_gate(side, false)) && lines[side].contains(country_gate(side, true)));
    }
}

void station_land_is_free(const World& world) {
    int used = 0;
    for (int z = kStationLand.z0; z <= kStationLand.z1; ++z) {
        for (int x = kStationLand.x0; x <= kStationLand.x1; ++x) {
            for (int h = 1; h <= 40; ++h) {
                if (world.get(kX0 + x, street_level + h, kZ0 + z) != air && ++used <= 5) {
                    std::println("{} on the station's land at {} {} {}", world.state(world.get(kX0 + x, street_level + h, kZ0 + z)), x, h, z);
                }
            }
        }
    }
    CHECK(used == 0);
}

void trams_run_on_tracks(const World& world) {
    for (const TramLine& line : tram_lines()) {
        CHECK(line.points.size() >= 2 && line.stops.size() >= 2);
        for (std::size_t i = 0; i + 1 < line.points.size(); ++i) {
            const auto [x0, z0] = line.points[i];
            const auto [x1, z1] = line.points[i + 1];
            const bool along_x = z0 == z1;
            for (int at = std::min(along_x ? x0 : z0, along_x ? x1 : z1) + 8; at <= std::max(along_x ? x0 : z0, along_x ? x1 : z1) - 8; ++at) {
                for (const int across : {-kTrack, kTrack}) {
                    const int x = kX0 + (along_x ? at : x0 + across), z = kZ0 + (along_x ? z0 + across : at);
                    for (int h = 1; h <= 4; ++h) {
                        if (world.get(x, street_level + h, z) != air) {
                            std::println("{} in the way of tram {} at {} {} {}", world.state(world.get(x, street_level + h, z)), line.name, x - kX0, h, z - kZ0);
                        }
                        CHECK(world.get(x, street_level + h, z) == air);
                    }
                }
            }
        }
    }
}

void lanes_are_clear(const World& world) {
    int blocked = 0;
    for (const Street& s : streets()) {
        for (const double lane : s.lanes()) {
            for (const double across : {-lane, lane}) {
                for (int at = s.from; at <= s.to; ++at) {
                    const int side = s.line + static_cast<int>(std::floor(across + 0.5)), x = s.north_south ? side : at, z = s.north_south ? at : side;
                    if (kHaymarket.holds(x, z, kHaymarket.island)) {
                        continue;  // traffic goes round it
                    }
                    const std::string floor = BlockState(world.state(world.get(kX0 + x, street_level, kZ0 + z))).name;
                    bool clear = floor.ends_with("_concrete") || floor == "cyan_terracotta" || floor == "polished_deepslate" || floor == "andesite";
                    for (int h = 1; h <= 4; ++h) {
                        clear = clear && world.get(kX0 + x, street_level + h, kZ0 + z) == air;
                    }
                    if (!clear && ++blocked <= 8) {
                        std::println("lane of {} at {} {} is not clear, on {}", s.name, x, z, floor);
                    }
                }
            }
        }
    }
    CHECK(blocked == 0);
}

void blocks_exist(const World& world) {
    std::set<std::string> known;
    std::ifstream colours(std::string(PROJECT_DIR) + "/config/block_colours.txt");
    for (std::string line; std::getline(colours, line);) {
        known.insert(line.substr(0, line.find(' ')));
    }
    for (const std::string& state : world.palette().states()) {
        const std::string name = BlockState(state).name;
        if (name != "air" && !known.contains(name)) {
            std::println("no such block: {}", name);
            CHECK(false);
        }
    }
}

void water_is_held(const World& world) {
    int loose = 0;
    std::vector<bool> water;
    for (const std::string& state : world.palette().states()) {
        water.push_back(BlockState(state).name == "water");
    }
    int seen = 0;
    for (int y = bottom_y + 1; y < street_level + 6; ++y) {
        for (int z = kZ0 + 1; z < kZ0 + kEdge; ++z) {
            for (int x = kX0 + 1; x < kX0 + kEdge; ++x) {
                if (!water[world.get(x, y, z)]) {
                    continue;
                }
                ++seen;
                if ((world.get(x, y - 1, z) == air || world.get(x + 1, y, z) == air || world.get(x - 1, y, z) == air || world.get(x, y, z + 1) == air || world.get(x, y, z - 1) == air) && ++loose <= 5) {
                    std::println("water runs out at {} {} {}", x - kX0, y - street_level, z - kZ0);
                }
            }
        }
    }
    CHECK(seen > 10000);  // the river and the harbour
    CHECK(loose == 0);
}

void all_of_it_can_be_walked(const World& world, const std::vector<metro::Spot>& spots) {
    Walker walker(world);
    walker.explore_from(kX0 + 285, street_level + 1, kZ0 + 350);  // the footpath before the station
    std::map<std::string, int> lost;
    int count = 0;
    for (const metro::Spot& s : spots) {
        if (!walker.reached(s.x, s.y, s.z)) {
            ++count;
            if (++lost[s.name] <= 3) {
                std::println("cannot reach {} at {} {} {}", s.name, s.x - kX0, s.y - street_level, s.z - kZ0);
            }
        }
    }
    std::println("{} places, {} out of reach", spots.size(), count);
    CHECK(count == 0);
}

}  // namespace

int main() {
    no_street_just_ends();
    main_roads_lead_out();
    const Atlas atlas(1);
    const auto world = std::make_unique<World>(aussie::kMelbourneX, aussie::kMelbourneZ);
    std::vector<metro::Spot> spots;
    generate_melbourne(*world, atlas, &spots);
    blocks_exist(*world);
    water_is_held(*world);
    station_land_is_free(*world);
    trams_run_on_tracks(*world);
    lanes_are_clear(*world);
    all_of_it_can_be_walked(*world, spots);
}

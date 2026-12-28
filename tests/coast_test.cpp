// Neighbouring regions must agree along their border, resorts must lie where they say, and nothing that grows, melts or
// falls may change once the live game takes over.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>
#include <print>
#include <string>
#include <vector>

#include "check.hpp"
#include "core/block_state.hpp"
#include "country/country.hpp"
#include "country/resort.hpp"
#include "country/roads.hpp"

namespace {

constexpr std::uint64_t kSeed = 1;

struct Built {
    std::unique_ptr<World> world;
    std::vector<BlockState> states;
    const BlockState& at(int x, int y, int z) const { return states[world->get(x, y, z)]; }
};

Built build(const Atlas& atlas, int rx, int rz) {
    Built made{std::make_unique<World>(rx, rz), {}};
    generate_country(*made.world, atlas);
    for (const std::string& text : made.world->palette().states()) {
        made.states.emplace_back(text);
    }
    return made;
}

bool is_water(const BlockState& s) {
    return s.name == "water" || s.name.starts_with("kelp") || s.name.ends_with("seagrass") || s.get("waterlogged") == "true";
}

// The highest block of soil or rock, looking down through plants, water and things that stand on the ground.
int ground_at(const Built& b, int x, int z) {
    static constexpr std::array kSoil{"stone", "sand", "red_sand", "sandstone", "red_sandstone", "gravel", "dirt", "grass_block", "coarse_dirt", "clay", "podzol", "moss_block",
                                      "andesite", "tuff", "calcite", "diorite", "snow_block", "packed_mud", "smooth_sandstone", "cobblestone", "mossy_cobblestone", "polished_diorite"};
    for (int y = top_y - 1; y > bottom_y; --y) {
        const std::string& name = b.at(x, y, z).name;
        if (std::ranges::find(kSoil, name) != kSoil.end() || name.ends_with("terracotta")) {
            return y;
        }
    }
    return bottom_y;
}

void borders_match(const Atlas& atlas, const Built& a, const Built& b, bool east) {
    const RoadLayers roads = lay_out_roads(atlas, a.world->x0() / region_size, a.world->z0() / region_size, find_coast(atlas, a.world->x0() / region_size, a.world->z0() / region_size));
    int compared = 0, shore = 0, worst = 0, off = 0, wrong_water = 0;
    for (int i = 0; i < region_size; ++i) {
        const int lx = east ? region_size - 1 : i, lz = east ? i : region_size - 1;
        const auto near_road = [&](const RoadCell& cell) { return cell.point != nullptr && cell.out < 36; };
        if (near_road(roads.minor(lx, lz)) || near_road(roads.freeway(lx, lz))) {
            continue;  // roads shape the land round them, and both sides read them from the same atlas
        }
        const int ax = a.world->x0() + lx, az = a.world->z0() + lz, bx = ax + (east ? 1 : 0), bz = az + (east ? 0 : 1);
        const double plan_a = atlas.ground(ax + 0.5, az + 0.5), plan_b = atlas.ground(bx + 0.5, bz + 0.5);
        const int ga = ground_at(a, ax, az), gb = ground_at(b, bx, bz);
        ++compared;
        // The step across the border may only be the land's own slope, give or take the rounding.
        const int step = std::abs(ga - gb), slope = static_cast<int>(std::ceil(std::abs(plan_a - plan_b)));
        worst = std::max(worst, step - slope);
        off += step > slope ? 1 : 0;
        if (std::abs(plan_a - sea_level) < 1.5) {
            ++shore;
        }
        const auto wet = [&](const Built& side, int x, int z) {
            const BlockState& s = side.at(x, sea_level, z);
            return is_water(s) || s.name.contains("ice");
        };
        wrong_water += wet(a, ax, az) != (plan_a < sea_level) || wet(b, bx, bz) != (plan_b < sea_level) ? 1 : 0;
    }
    std::println("border: {} columns compared, {} at the waterline, {} steps beyond the slope (worst {}), {} wet where dry or dry where wet", compared, shore, off, worst, wrong_water);
    CHECK(compared > 200);
    CHECK(worst <= 0);
    CHECK(wrong_water == 0);
}

int all_faults = 0;

bool lit(const BlockState& s) {
    if (s.name.contains("campfire") || s.name.contains("candle")) {
        return s.get("lit") == "true";
    }
    return s.name.contains("lantern") || s.name.contains("torch") || s.name == "end_rod";
}

void stays_as_built(const Built& b) {
    std::map<std::string, int> faults;
    const World& w = *b.world;
    const auto fault = [&](const std::string& what, int x, int y, int z) {
        if (++faults[what] <= 3) {
            std::println("  {} at {} {} {} on {}", what, x - w.x0(), y, z - w.z0(), b.at(x, y - 1, z).name);
        }
    };
    const auto lit_near = [&](int x, int y, int z) {
        constexpr int kMelts = 3;
        for (int i = -kMelts; i <= kMelts; ++i) {
            for (int j = -kMelts; j <= kMelts; ++j) {
                for (int k = -kMelts; k <= kMelts; ++k) {
                    if (std::abs(i) + std::abs(j) + std::abs(k) <= kMelts && lit(b.at(x + i, y + j, z + k))) {
                        return true;
                    }
                }
            }
        }
        return false;
    };
    const auto in = [](const std::string& name, const auto& list) { return std::ranges::find(list, name) != list.end(); };
    static constexpr std::array kEarth{"grass_block", "dirt", "podzol", "coarse_dirt", "moss_block", "farmland", "mud", "rooted_dirt"};
    static constexpr std::array kDryEarth{"sand", "red_sand", "terracotta"};
    static constexpr std::array kFlowers{"short_grass", "fern", "poppy", "dandelion", "cornflower", "oxeye_daisy", "azure_bluet", "allium", "bush", "sweet_berry_bush"};
    // Most blocks are rock that nothing can happen to.
    std::vector<bool> solid;
    for (const BlockState& s : b.states) {
        solid.push_back(s.name == "air" || s.name == "stone" || s.name == "dirt" || s.name == "grass_block" || s.name.ends_with("terracotta") || s.name.ends_with("sandstone"));
    }
    for (int z = w.z0(); z < w.z0() + region_size; ++z) {
        for (int x = w.x0(); x < w.x0() + region_size; ++x) {
            for (int y = bottom_y + 1; y < top_y - 1; ++y) {
                const BlockId id = w.get(x, y, z);
                if (solid[id]) {
                    continue;
                }
                const BlockState& s = b.states[id];
                const BlockState& below = b.at(x, y - 1, z);
                const bool earth = in(below.name, kEarth);
                const bool inside = x > w.x0() && z > w.z0() && x < w.x0() + region_size - 1 && z < w.z0() + region_size - 1;
                if (in(s.name, kFlowers) || (s.name.ends_with("tulip") && !s.name.starts_with("potted"))) {
                    if (!earth) {
                        fault("plant without soil", x, y, z);
                    }
                } else if (s.name.ends_with("dry_grass") || s.name == "dead_bush") {
                    if (!earth && !in(below.name, kDryEarth) && !below.name.ends_with("_terracotta")) {
                        fault("dry plant without soil", x, y, z);
                    }
                } else if (s.name == "sand" || s.name == "red_sand" || s.name == "gravel") {
                    if (below.name == "air" || below.name == "water" || is_water(below)) {
                        fault("loose block over nothing", x, y, z);
                    }
                } else if (s.name == "cactus") {
                    if (below.name != "cactus" && below.name != "sand" && below.name != "red_sand") {
                        fault("cactus without sand", x, y, z);
                    }
                    for (const Dir d : all_dirs) {
                        const std::string& beside = b.at(x + dx(d), y, z + dz(d)).name;
                        if (inside && beside != "air" && beside != "snow" && !beside.ends_with("dry_grass") && beside != "dead_bush") {
                            fault("cactus touched by " + beside, x, y, z);
                        }
                    }
                } else if (s.name == "sugar_cane" && below.name != "sugar_cane") {
                    bool wet = false;
                    for (const Dir d : all_dirs) {
                        wet |= is_water(b.at(x + dx(d), y - 1, z + dz(d)));
                    }
                    if (!wet) {
                        fault("sugar cane without water", x, y, z);
                    }
                } else if (s.name.contains("_coral") && !s.name.starts_with("dead_")) {
                    bool wet = s.get("waterlogged") == "true";
                    for (const Dir d : all_dirs) {
                        wet |= is_water(b.at(x + dx(d), y, z + dz(d)));
                    }
                    wet |= is_water(b.at(x, y + 1, z)) || is_water(below);
                    if (!wet) {
                        fault("coral out of water", x, y, z);
                    }
                } else if (s.name == "kelp_plant" || s.name == "kelp" || s.name.ends_with("seagrass")) {
                    const BlockState& above = b.at(x, y + 1, z);
                    if (!is_water(above) && !above.name.contains("ice")) {
                        fault("water plant in the air", x, y, z);
                    }
                    if (below.name == "water" || below.name == "air") {
                        fault("water plant without a bed", x, y, z);
                    }
                    if (s.name == "kelp_plant" && !above.name.starts_with("kelp")) {
                        fault("kelp without a tip", x, y, z);
                    }
                } else if (s.name == "snow" || s.name == "ice") {
                    if (lit_near(x, y, z)) {
                        fault(s.name + " near a light", x, y, z);
                    }
                    if (s.name == "snow" && (below.name.contains("ice") || below.name == "air" || below.name.ends_with("_slab") || below.name.ends_with("_stairs"))) {
                        fault("snow without support", x, y, z);
                    }
                } else if (s.name.ends_with("carpet") || s.name == "sea_pickle") {
                    if (below.name == "air" || below.name == "water") {
                        fault(s.name + " over nothing", x, y, z);
                    }
                } else if (s.name == "water" && y >= sea_level - 6 && inside) {
                    // Water beside air runs out.
                    for (const Dir d : all_dirs) {
                        if (b.at(x + dx(d), y, z + dz(d)).name == "air") {
                            fault("water about to spill", x, y, z);
                        }
                    }
                }
            }
        }
    }
    int total = 0;
    for (const auto& [what, count] : faults) {
        std::println("  {}: {}", what, count);
        total += count;
    }
    std::println("region {},{}: {} blocks would change", w.x0() / region_size, w.z0() / region_size, total);
    all_faults += total;
}

void resorts_keep_their_word(const Atlas& atlas, const Built& b, int rx, int rz) {
    const Coast coast = find_coast(atlas, rx, rz), again = find_coast(atlas, rx, rz);
    CHECK(coast.resorts.size() == again.resorts.size());
    for (std::size_t i = 0; i < coast.resorts.size(); ++i) {
        const Resort& r = coast.resorts[i];
        CHECK(r.seed == again.resorts[i].seed && r.x == again.resorts[i].x && r.zones.size() == again.resorts[i].zones.size());
        CHECK(r.lane != nullptr && r.lane->kind == RoadKind::paved);
        for (const Zone& zone : r.zones) {
            CHECK(b.world->inside(zone.x0, zone.y, zone.z0) && b.world->inside(zone.x1, zone.y, zone.z1));
            if (zone.kind == ZoneKind::promenade || zone.kind == ZoneKind::car_park || zone.kind == ZoneKind::pier) {
                const int x = (zone.x0 + zone.x1) / 2, z = (zone.z0 + zone.z1) / 2;
                CHECK(b.at(x, zone.y, z).name != "air" && b.at(x, zone.y + 2, z).name == "air");
            }
            if (zone.kind == ZoneKind::swimming) {
                CHECK(is_water(b.at((zone.x0 + zone.x1) / 2, sea_level - 1, (zone.z0 + zone.z1) / 2)) || b.at((zone.x0 + zone.x1) / 2, sea_level, (zone.z0 + zone.z1) / 2).name != "air");
            }
        }
    }
    std::println("region {},{}: {} resorts as described", rx, rz, coast.resorts.size());
}

}  // namespace

int main() {
    const Atlas atlas(kSeed);
    // A beach, a cold bay with a coastal neighbour to the east, and that neighbour.
    const Built west = build(atlas, -4, 3), east = build(atlas, -3, 3), north = build(atlas, 3, 3), south = build(atlas, 3, 4), beach = build(atlas, 0, 1), desert = build(atlas, -3, -3), reef = build(atlas, 4, 3);
    borders_match(atlas, west, east, true);
    borders_match(atlas, north, south, false);
    borders_match(atlas, north, reef, true);
    for (const Built* b : {&west, &east, &north, &south, &beach, &desert, &reef}) {
        stays_as_built(*b);
    }
    CHECK(all_faults == 0);
    resorts_keep_their_word(atlas, beach, 0, 1);
    resorts_keep_their_word(atlas, west, -4, 3);
    resorts_keep_their_word(atlas, south, 3, 4);
}

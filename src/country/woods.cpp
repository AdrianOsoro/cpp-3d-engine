#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "country/nature.hpp"
#include "detail/trees.hpp"

namespace nature {

namespace {

constexpr int kGrid = 6;      // between trees
constexpr int kGiantGrid = 46;
constexpr int kBand = 10;     // trees this close to a border are grown alike from both sides
constexpr double kPatch = 230;  // size of one wood
constexpr double kTreeLine = 176;

int floor_div(int a, int b) { return a >= 0 ? a / b : -((b - 1 - a) / b); }

struct Stand {
    double density;  // chance of a tree on each place of the grid
    std::vector<std::pair<WildTree, double>> trees;
};

const Stand& stand_of(Wood wood) {
    static const std::array<Stand, 14> kStands{{
        {0, {}},
        {0.03, {{WildTree::shrub, 3}, {WildTree::small_spruce, 1}, {WildTree::juniper, 2}}},
        {0.035, {{WildTree::old_oak, 2}, {WildTree::young_birch, 1}, {WildTree::shrub, 3}}},
        {0.68, {{WildTree::old_oak, 5}, {WildTree::beech, 2}, {WildTree::alder, 1}, {WildTree::shrub, 2}, {WildTree::dead, 0.3}}},
        {0.62, {{WildTree::beech, 7}, {WildTree::old_oak, 1}, {WildTree::shrub, 1}}},
        {0.62, {{WildTree::tall_birch, 5}, {WildTree::young_birch, 3}, {WildTree::shrub, 1}}},
        {0.66, {{WildTree::scots_pine, 8}, {WildTree::small_spruce, 1}, {WildTree::dead, 0.5}, {WildTree::juniper, 1}}},
        {0.8, {{WildTree::dark_spruce, 7}, {WildTree::small_spruce, 2}, {WildTree::dead, 0.4}}},
        {0.4, {{WildTree::blossom, 7}, {WildTree::young_birch, 1}, {WildTree::shrub, 1}}},
        {0.62, {{WildTree::maple_red, 3}, {WildTree::maple_orange, 3}, {WildTree::maple_yellow, 2}, {WildTree::poplar, 2}, {WildTree::tall_birch, 0.7}}},
        {0.72, {{WildTree::jungle, 5}, {WildTree::shrub, 3}, {WildTree::bamboo, 1}}},
        {0.85, {{WildTree::bamboo, 9}, {WildTree::jungle, 0.6}}},
        {0.05, {{WildTree::juniper, 4}, {WildTree::scots_pine, 1.5}, {WildTree::young_birch, 1}}},
        {0.035, {{WildTree::dead, 1}, {WildTree::juniper, 2}, {WildTree::alder, 1}}},
    }};
    return kStands[static_cast<std::size_t>(wood)];
}

std::optional<WildTree> giant_of(Wood wood) {
    switch (wood) {
        case Wood::oak:
        case Wood::meadow: return WildTree::giant_oak;
        case Wood::pine:
        case Wood::dark_spruce: return WildTree::giant_spruce;
        case Wood::jungle: return WildTree::giant_jungle;
        default: return std::nullopt;
    }
}

class Planter {
public:
    explicit Planter(Wild& wild) : g_(wild), w_(wild.world), noise_(stream_seed(wild.atlas.seed(), "woods")) {
        for (const auto& road : g_.roads.roads) {
            for (const RoadPoint& p : road->points) {
                if (p.x > w_.x0() - 60 && p.x < w_.x0() + region_size + 60 && p.z > w_.z0() - 60 && p.z < w_.z0() + region_size + 60) {
                    road_points_.push_back({p.x, p.z, half_width_of(road->kind)});
                }
            }
        }
    }

    Map<Wood> plant() {
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                wood_(x, z) = wood_at(g_.atlas, g_.wx(x), g_.wz(z), g_.height(x, z), g_.weather.rough(x, z));
            }
        }
        note_soils();
        floors();
        giants();
        trees();
        litter();
        mushrooms();
        undergrowth();
        snow_on_trees();
        return std::move(wood_);
    }

private:
    struct RoadSpot {
        double x, z, half;
    };

    void note_soils() {
        for (const std::string& state : w_.palette().states()) {
            const std::string_view name = std::string_view(state).substr(0, state.find('['));
            static constexpr std::array<std::string_view, 8> kSoils{"minecraft:grass_block", "minecraft:podzol", "minecraft:moss_block", "minecraft:coarse_dirt",
                                                                    "minecraft:dirt", "minecraft:snow_block", "minecraft:mud", "minecraft:rooted_dirt"};
            soil_.push_back(std::ranges::contains(kSoils, name) ? 1 : 0);
        }
    }
    bool is_soil(BlockId id) const { return id < soil_.size() && soil_[id]; }

    double clearing(double x, double z) const { return smoothstep(0.24, 0.36, noise2(noise_ ^ 1, x / 34, z / 34)); }

    // Leaf mould, needles, moss and mud, in patches.
    void floors() {
        const BlockId podzol = w_.id("podzol[snowy=false]"), moss = w_.id("moss_block"), coarse = w_.id("coarse_dirt"), mud = w_.id("mud"), rooted = w_.id("rooted_dirt"),
                      grass = w_.id("grass_block[snowy=false]"), water = w_.id("water[level=0]");
        for (const BlockId id : {podzol, moss, coarse, mud, rooted, grass}) {
            soil_.resize(std::max<std::size_t>(soil_.size(), id + 1u), 0);
            soil_[id] = 1;
        }
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const Wood wood = wood_(x, z);
                const int gx = g_.wx(x), gz = g_.wz(z), y = g_.top(x, z);
                if (wood == Wood::none || g_.used(x, z) || g_.waters.out(x, z) < 3 || g_.road_distance(x, z) < 1.5 || !is_soil(w_.get(gx, y, gz))) {
                    continue;
                }
                const bool cold = g_.climate(x, z) == Climate::cold || y > kTreeLine - 8;
                const double p = 0.72 * noise2(noise_ ^ 2, gx / 13.0, gz / 13.0) + 0.28 * unit_at(noise_, gx, 1, gz);
                const double q = 0.72 * noise2(noise_ ^ 3, gx / 9.0, gz / 9.0) + 0.28 * unit_at(noise_, gx, 2, gz);
                std::optional<BlockId> floor;
                switch (wood) {
                    case Wood::oak: floor = p > 0.62 ? podzol : q > 0.68 ? moss : q < 0.2 ? coarse : grass; break;
                    case Wood::beech: floor = p > 0.42 ? podzol : q > 0.7 ? moss : q < 0.24 ? rooted : grass; break;
                    case Wood::birch: floor = p > 0.74 ? podzol : q > 0.74 ? moss : grass; break;
                    case Wood::pine: floor = p > 0.3 ? podzol : q > 0.62 ? coarse : grass; break;
                    case Wood::dark_spruce: floor = p > 0.48 ? podzol : q > 0.5 ? moss : q < 0.25 ? coarse : grass; break;
                    case Wood::autumn: floor = p > 0.64 ? podzol : q < 0.18 ? coarse : grass; break;
                    case Wood::jungle: floor = p > 0.6 ? moss : q > 0.66 ? rooted : q < 0.2 ? podzol : grass; break;
                    case Wood::bamboo: floor = p > 0.4 ? podzol : grass; break;
                    case Wood::heath: floor = p > 0.66 ? coarse : q > 0.7 ? podzol : grass; break;
                    case Wood::moor: floor = p > 0.64 ? mud : p > 0.52 ? moss : q > 0.6 ? coarse : grass; break;
                    default: floor = q > 0.76 ? moss : q < 0.14 ? coarse : grass; break;
                }
                if (cold && (wood == Wood::open || wood == Wood::meadow || wood == Wood::birch || p < 0.56)) {
                    continue;  // the snow stays, but for bare patches under the trees
                }
                w_.set(gx, y, gz, *floor);
                // Pools on the moor, each level with the ground all round it.
                if (wood == Wood::moor && p > 0.67 && !cold && g_.inside(x, z, 2) && g_.span(x, z, 1) == std::pair{y, y}) {
                    w_.set(gx, y, gz, water);
                    w_.set(gx, y - 1, gz, mud);
                }
            }
        }
    }

    double road_away(double x, double z) const {
        double nearest = 1e6;
        for (const RoadSpot& p : road_points_) {
            nearest = std::min(nearest, std::hypot(p.x - x, p.z - z) - p.half);
        }
        return nearest;
    }

    // Where a tree's trunk would start, or nothing if none can stand there. Near and beyond the border only what both
    // regions know counts.
    std::optional<int> footing(int x, int z) const {
        const int gx = g_.wx(x), gz = g_.wz(z);
        if (g_.inside(x, z) && (g_.used(x, z) || w_.get(gx, g_.top(x, z) + 1, gz) != air)) {
            return std::nullopt;
        }
        if (g_.inside(x, z, kBand)) {
            const int y = g_.top(x, z);
            const BlockId above = w_.get(gx, y + 1, gz);
            if (g_.used(x, z) || g_.road_distance(x, z) < 5 || g_.waters.out(x, z) < 1.5 || y <= sea_level + 2 || above != air || w_.get(gx, y + 8, gz) != air ||
                !is_soil(w_.get(gx, y, gz))) {
                return std::nullopt;
            }
            return y + 1;
        }
        constexpr double kFieldReach = 36;  // fields and houses lie no further from a road
        const auto land = [&](int ox, int oz) { return static_cast<int>(std::clamp(g_.atlas.ground(gx + ox + 0.5, gz + oz + 0.5), bottom_y + 3.0, top_y - 30.0)); };
        const int y = land(0, 0);
        if (y <= sea_level + 2 || y - std::min({land(1, 0), land(-1, 0), land(0, 1), land(0, -1)}) > 2) {
            return std::nullopt;
        }
        const auto river = g_.atlas.rivers().near(gx + 0.5, gz + 0.5);
        const int rx = floor_div(gx, region_size), rz = floor_div(gz, region_size);
        if ((river && river->out < 3) || g_.atlas.city(rx, rz) || g_.atlas.city(floor_div(gx + kBand, region_size), rz) || g_.atlas.city(floor_div(gx - kBand, region_size), rz) ||
            g_.atlas.city(rx, floor_div(gz + kBand, region_size)) || g_.atlas.city(rx, floor_div(gz - kBand, region_size)) || road_away(gx, gz) < kFieldReach) {
            return std::nullopt;
        }
        return y + 1;
    }

    WildTree choose(const Stand& stand, Rng& rng) const {
        double total = 0;
        for (const auto& [kind, weight] : stand.trees) {
            total += weight;
        }
        double at = rng.range(0, total);
        for (const auto& [kind, weight] : stand.trees) {
            at -= weight;
            if (at < 0) {
                return kind;
            }
        }
        return stand.trees.front().first;
    }

    // A few very large trees, each with room round it.
    void giants() {
        for (int cz = 0; cz < region_size / kGiantGrid; ++cz) {
            for (int cx = 0; cx < region_size / kGiantGrid; ++cx) {
                Rng rng(hash_at(noise_ ^ 0x91, w_.x0() + cx, 0, w_.z0() + cz));
                const int x = cx * kGiantGrid + rng.pick(8, kGiantGrid - 8), z = cz * kGiantGrid + rng.pick(8, kGiantGrid - 8);
                if (!g_.inside(x, z, 20)) {
                    continue;
                }
                const auto kind = giant_of(wood_(x, z));
                if (!kind || !rng.chance(wood_(x, z) == Wood::jungle ? 0.7 : wood_(x, z) == Wood::meadow ? 0.12 : 0.3) || g_.top(x, z) > 140) {
                    continue;
                }
                const auto [low, high] = g_.span(x, z, 2);
                if (high - low > 2 || !g_.is_free(x, z, 9, 7)) {
                    continue;
                }
                grow_wild_tree(w_, x + w_.x0(), high + 1, z + w_.z0(), *kind, Rng(rng.bits()));
                crowd(x, z, *kind == WildTree::giant_oak ? 9 : 6);
            }
        }
    }

    void crowd(int x, int z, int reach) {
        for (int oz = -reach; oz <= reach; ++oz) {
            for (int ox = -reach; ox <= reach; ++ox) {
                if (g_.inside(x + ox, z + oz) && std::hypot(ox, oz) <= reach) {
                    crowded_(x + ox, z + oz) = 1;
                }
            }
        }
    }

    void trees() {
        for (int cz = floor_div(w_.z0() - kBand, kGrid); cz <= floor_div(w_.z0() + region_size + kBand, kGrid); ++cz) {
            for (int cx = floor_div(w_.x0() - kBand, kGrid); cx <= floor_div(w_.x0() + region_size + kBand, kGrid); ++cx) {
                Rng rng(hash_at(noise_ ^ 0x92, cx, 0, cz));
                const int gx = cx * kGrid + rng.pick(0, kGrid - 1), gz = cz * kGrid + rng.pick(0, kGrid - 1);
                const int x = gx - w_.x0(), z = gz - w_.z0();
                const double roll = rng.unit();
                if (roll > 0.86 || !g_.inside(x, z, -kBand) || (g_.inside(x, z) && crowded_(x, z))) {
                    continue;
                }
                const auto y = footing(x, z);
                if (!y) {
                    continue;
                }
                const bool within = g_.inside(x, z, kBand);
                const Wood wood = within ? wood_(x, z) : wood_at(g_.atlas, gx, gz, *y, rough_warmth(g_.atlas, gx, gz));
                const Stand& stand = stand_of(wood);
                const double thin = smoothstep(kTreeLine + 6, kTreeLine - 40, *y);
                if (stand.trees.empty() || roll > stand.density * (stand.density > 0.3 ? 0.06 + 0.94 * clearing(gx, gz) : 1) * thin) {
                    continue;
                }
                WildTree kind = choose(stand, rng);
                const auto river = within ? static_cast<double>(g_.waters.out(x, z)) : 100;
                if (river < 8 && *y < 130 && wood != Wood::jungle && wood != Wood::bamboo && rng.chance(0.45)) {
                    kind = rng.chance(0.5) ? WildTree::willow : WildTree::alder;
                }
                if (*y > kTreeLine - 30 && kind != WildTree::juniper && kind != WildTree::shrub) {
                    kind = WildTree::small_spruce;  // stunted near the tree line
                }
                if (!within && reach_of(kind) > kBand) {
                    continue;
                }
                if (within && near_building(x, z, reach_of(kind) - 1)) {
                    kind = WildTree::shrub;
                }
                grow_wild_tree(w_, gx, *y, gz, kind, Rng(rng.bits()));
            }
        }
    }

    bool near_building(int x, int z, int reach) const {
        for (int oz = -1; oz <= 1; ++oz) {
            for (int ox = -1; ox <= 1; ++ox) {
                if (g_.inside(x + ox * reach, z + oz * reach) && g_.used(x + ox * reach, z + oz * reach)) {
                    return true;
                }
            }
        }
        return false;
    }

    // Trunks that fell, and stumps.
    void litter() {
        constexpr int kEvery = 26;
        for (int cz = 0; cz < region_size / kEvery; ++cz) {
            for (int cx = 0; cx < region_size / kEvery; ++cx) {
                Rng rng(hash_at(noise_ ^ 0x93, w_.x0() + cx, 0, w_.z0() + cz));
                const int x = cx * kEvery + rng.pick(3, kEvery - 3), z = cz * kEvery + rng.pick(3, kEvery - 3);
                if (!g_.inside(x, z, 12) || !rng.chance(0.6)) {
                    continue;
                }
                const Wood wood = wood_(x, z);
                std::string_view log;
                switch (wood) {
                    case Wood::oak: log = "oak_log"; break;
                    case Wood::beech: log = "pale_oak_log"; break;
                    case Wood::birch: log = "birch_log"; break;
                    case Wood::pine:
                    case Wood::dark_spruce: log = "spruce_log"; break;
                    case Wood::autumn: log = "dark_oak_log"; break;
                    case Wood::jungle: log = "jungle_log"; break;
                    default: continue;
                }
                const Dir along = all_dirs[rng.pick(0, 3)];
                const int length = rng.pick(4, 9);
                const BlockId lying = w_.id(std::string(log) + (dx(along) != 0 ? "[axis=x]" : "[axis=z]")), upright = w_.id(std::string(log) + "[axis=y]");
                const int y = g_.top(x, z) + 1;
                const auto open = [&](int px, int pz) {
                    return !g_.used(px, pz) && g_.road_distance(px, pz) > 3 && g_.waters.out(px, pz) > 2 && w_.get(g_.wx(px), y, g_.wz(pz)) == air;
                };
                if (!open(x, z) || !is_soil(w_.get(g_.wx(x), y - 1, g_.wz(z)))) {
                    continue;
                }
                w_.set(g_.wx(x), y, g_.wz(z), upright);  // the stump
                if (rng.chance(0.35)) {
                    continue;
                }
                int lies = 0;
                for (int i = 2; i < 2 + length; ++i) {
                    const int px = x + dx(along) * i, pz = z + dz(along) * i;
                    if (!open(px, pz) || g_.top(px, pz) > y - 1 || g_.top(px, pz) < y - 2) {
                        break;
                    }
                    ++lies;
                }
                if (lies < 3) {
                    continue;
                }
                const BlockId moss = w_.id("moss_carpet"), shelf = w_.id("shelf_mushroom[age=1,facing=" + std::string(name_of(turn(along, 1))) + "]");
                for (int i = 2; i < 2 + lies; ++i) {
                    const int px = g_.wx(x + dx(along) * i), pz = g_.wz(z + dz(along) * i);
                    w_.set(px, y, pz, lying);
                    if (rng.chance(0.4)) {
                        w_.set_if_air(px, y + 1, pz, moss);
                    } else if (rng.chance(0.25)) {
                        w_.set_if_air(px + dx(turn(along, 1)), y, pz + dz(turn(along, 1)), shelf);
                    }
                }
            }
        }
    }

    // Mushrooms in rings. On podzol they bear daylight, and where five or more stand close together none spreads.
    void mushrooms() {
        constexpr int kEvery = 32, kLeast = 6;
        const BlockId podzol = w_.id("podzol[snowy=false]"), brown = w_.id("brown_mushroom"), red = w_.id("red_mushroom");
        static constexpr std::array<std::pair<int, int>, 12> kRing{{{2, 0}, {2, 1}, {1, 2}, {0, 2}, {-1, 2}, {-2, 1}, {-2, 0}, {-2, -1}, {-1, -2}, {0, -2}, {1, -2}, {2, -1}}};
        for (int cz = 0; cz < region_size / kEvery; ++cz) {
            for (int cx = 0; cx < region_size / kEvery; ++cx) {
                Rng rng(hash_at(noise_ ^ 0x94, w_.x0() + cx, 0, w_.z0() + cz));
                const int x = cx * kEvery + rng.pick(4, kEvery - 4), z = cz * kEvery + rng.pick(4, kEvery - 4), y = g_.top(x, z);
                const Wood wood = wood_(x, z);
                const bool grows = wood == Wood::oak || wood == Wood::beech || wood == Wood::pine || wood == Wood::dark_spruce || wood == Wood::autumn || wood == Wood::birch;
                if (!grows || !rng.chance(0.5) || g_.weather.rough(x, z) < kColdFrom + 0.02) {
                    continue;
                }
                std::vector<std::pair<int, int>> spots;
                for (const auto& [ox, oz] : kRing) {
                    const int px = x + ox, pz = z + oz;
                    if (g_.top(px, pz) == y && !g_.used(px, pz) && g_.road_distance(px, pz) > 2 && g_.waters.out(px, pz) > 2 && w_.get(g_.wx(px), y + 1, g_.wz(pz)) == air &&
                        is_soil(w_.get(g_.wx(px), y, g_.wz(pz)))) {
                        spots.emplace_back(px, pz);
                    }
                }
                if (spots.size() < kLeast) {
                    continue;
                }
                const BlockId kind = rng.chance(0.45) ? red : brown;
                for (const auto& [px, pz] : spots) {
                    w_.set(g_.wx(px), y, g_.wz(pz), podzol);
                    w_.set(g_.wx(px), y + 1, g_.wz(pz), kind);
                }
            }
        }
    }

    void undergrowth() {
        const auto both = [&](std::string_view name) { return std::pair{w_.id(std::string(name) + "[half=lower]"), w_.id(std::string(name) + "[half=upper]")}; };
        const auto tall_grass = both("tall_grass"), large_fern = both("large_fern"), lilac = both("lilac"), sunflower = both("sunflower"), rose = both("rose_bush"), peony = both("peony");
        const BlockId grass = w_.id("short_grass"), fern = w_.id("fern"), bush = w_.id("bush"), moss_carpet = w_.id("moss_carpet"), red_shrub = w_.id("red_shrub"),
                      lily = w_.id("lily_of_the_valley"), allium = w_.id("allium"), dry_grass = w_.id("short_dry_grass"), tall_dry = w_.id("tall_dry_grass"),
                      fireflies = w_.id("firefly_bush"), azalea = w_.id("azalea"), flowering = w_.id("flowering_azalea"), melon = w_.id("melon");
        std::array<BlockId, 16> leaf_litter{}, petals{}, wildflowers{};
        for (std::size_t i = 0; i < 16; ++i) {
            const std::string facing = "[facing=" + std::string(name_of(all_dirs[i / 4])) + ",", count = std::to_string(i % 4 + 1) + "]";
            leaf_litter[i] = w_.id("leaf_litter" + facing + "segment_amount=" + count);
            petals[i] = w_.id("pink_petals" + facing + "flower_amount=" + count);
            wildflowers[i] = w_.id("wildflowers" + facing + "flower_amount=" + count);
        }
        static constexpr std::array kFlowers{"poppy", "dandelion", "cornflower", "oxeye_daisy", "azure_bluet", "allium", "pink_tulip", "red_tulip", "white_tulip", "orange_tulip"};
        std::array<BlockId, kFlowers.size()> flowers{};
        for (std::size_t i = 0; i < flowers.size(); ++i) {
            flowers[i] = w_.id(kFlowers[i]);
        }
        const std::array tall_flowers{lilac, sunflower, rose, peony};
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const Wood wood = wood_(x, z);
                const int gx = g_.wx(x), gz = g_.wz(z), y = g_.top(x, z);
                if (wood == Wood::none || g_.used(x, z) || g_.waters.out(x, z) < 2.5 || g_.road_distance(x, z) < 1 || w_.get(gx, y + 1, gz) != air) {
                    continue;
                }
                const BlockId under = w_.get(gx, y, gz);
                if (!is_soil(under) || w_.state(under) == "minecraft:snow_block") {
                    continue;
                }
                const double roll = unit_at(noise_ ^ 4, gx, 0, gz), patch = noise2(noise_ ^ 5, gx / 10.0, gz / 10.0);
                const auto any = static_cast<std::size_t>(hash_at(noise_ ^ 6, gx, 0, gz) % 16);
                const auto set = [&](BlockId id) { w_.set(gx, y + 1, gz, id); };
                const auto set_pair = [&](const std::pair<BlockId, BlockId>& pair) {
                    if (w_.get(gx, y + 2, gz) == air) {
                        w_.set(gx, y + 1, gz, pair.first);
                        w_.set(gx, y + 2, gz, pair.second);
                    }
                };
                switch (wood) {
                    case Wood::oak:
                        roll < 0.14 ? set(grass) : roll < 0.2 + 0.12 * patch ? set(leaf_litter[any]) : roll > 0.97 ? set(bush) : roll > 0.93 && patch > 0.6 ? set(fern) : void();
                        break;
                    case Wood::beech:
                        roll < 0.42 + 0.3 * patch ? set(leaf_litter[any]) : roll > 0.97 ? set(fern) : void();
                        break;
                    case Wood::birch:
                        roll < 0.3 ? set(grass) : roll < 0.36 ? set_pair(tall_grass) : roll < 0.36 + 0.16 * patch ? set(lily) : roll > 0.96 ? set(wildflowers[any]) : void();
                        break;
                    case Wood::pine:
                        roll < 0.05 ? set(fern) : roll < 0.09 && patch > 0.55 ? set(moss_carpet) : roll > 0.985 ? set(bush) : void();
                        break;
                    case Wood::dark_spruce:
                        roll < 0.12 + 0.12 * patch ? set(fern) : roll < 0.3 && patch > 0.55 ? set_pair(large_fern) : roll > 0.9 ? set(moss_carpet) : void();
                        break;
                    case Wood::blossom:
                        roll < 0.25 + 0.4 * patch ? set(petals[any]) : roll < 0.78 ? (roll > 0.68 ? set(grass) : void()) : roll > 0.97 ? set_pair(peony) : void();
                        break;
                    case Wood::autumn:
                        roll < 0.18 + 0.25 * patch ? set(leaf_litter[any]) : roll > 0.95 ? set(red_shrub) : roll > 0.8 ? set(grass) : void();
                        break;
                    case Wood::jungle:
                        roll < 0.2 ? set(grass) : roll < 0.34 ? set(fern) : roll < 0.44 ? set_pair(large_fern) : roll > 0.997 ? set(melon) : roll > 0.975 ? set(azalea) : roll > 0.96 ? set(flowering) : void();
                        break;
                    case Wood::bamboo:
                        roll < 0.08 ? set(grass) : roll > 0.94 ? set(leaf_litter[any]) : void();
                        break;
                    case Wood::heath:
                        roll < 0.34 * smoothstep(0.35, 0.6, patch) ? set(allium) : roll < 0.45 && patch > 0.4 ? set(petals[any]) : roll < 0.6 ? set(dry_grass) : roll > 0.95 ? set(bush) : void();
                        break;
                    case Wood::moor:
                        roll < 0.26 ? set(dry_grass) : roll < 0.4 && patch > 0.45 ? set_pair(tall_grass) : roll < 0.5 ? set(tall_dry) : roll > 0.99 ? set(fireflies) : roll > 0.93 ? set(moss_carpet) : void();
                        break;
                    default: {
                        // Flowers grow in drifts of one kind each.
                        const double drift = noise2(noise_ ^ 7, gx / 15.0, gz / 15.0);
                        const auto kind = static_cast<std::size_t>(noise2(noise_ ^ 8, gx / 31.0, gz / 31.0) * 29) % flowers.size();
                        const double much = wood == Wood::meadow ? 0.5 : 0.12;
                        if (roll < much * smoothstep(0.5, 0.75, drift)) {
                            roll < 0.03 && wood == Wood::meadow ? set_pair(tall_flowers[kind % 4]) : set(flowers[kind]);
                        } else if (roll > 0.72) {
                            set(grass);
                        } else if (roll > 0.68) {
                            wood == Wood::meadow ? set_pair(tall_grass) : set(grass);
                        } else if (roll > 0.64) {
                            set(wildflowers[any]);
                        }
                        break;
                    }
                }
            }
        }
    }

    void snow_on_trees() {
        std::vector<unsigned char> leafy;
        for (const std::string& state : w_.palette().states()) {
            leafy.push_back(state.contains("_leaves") ? 1 : 0);
        }
        const BlockId snow = w_.id("snow[layers=1]");
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const int low = g_.top(x, z);
                if (low < 158 || g_.weather.rough(x, z) < kColdFrom + 0.012) {
                    continue;  // in the cold everything gets its cover later
                }
                const int gx = g_.wx(x), gz = g_.wz(z);
                for (int y = std::min(top_y - 2, low + 44); y > low + 1; --y) {
                    const BlockId id = w_.get(gx, y, gz);
                    if (id != air) {
                        if (id < leafy.size() && leafy[id] && unit_at(noise_ ^ 9, gx, 0, gz) < 0.8) {
                            w_.set(gx, y + 1, gz, snow);
                        }
                        break;
                    }
                }
            }
        }
    }

    Wild& g_;
    World& w_;
    std::uint64_t noise_;
    Map<Wood> wood_;
    Map<unsigned char> crowded_;
    std::vector<unsigned char> soil_;
    std::vector<RoadSpot> road_points_;
};

}  // namespace

Wood wood_at(const Atlas& atlas, double x, double z, double height, double warmth) {
    if (warmth > kSavannaFrom || height <= sea_level + 2) {
        return Wood::none;
    }
    const std::uint64_t seed = stream_seed(atlas.seed(), "kinds of wood");
    // Each wood is the land nearest to its middle, with borders that wander.
    const double bx = x + 70 * (noise2(seed ^ 1, x / 60, z / 60) - 0.5) + 16 * (noise2(seed ^ 2, x / 12, z / 12) - 0.5);
    const double bz = z + 70 * (noise2(seed ^ 3, x / 60, z / 60) - 0.5) + 16 * (noise2(seed ^ 4, x / 12, z / 12) - 0.5);
    const int cx = static_cast<int>(std::floor(bx / kPatch)), cz = static_cast<int>(std::floor(bz / kPatch));
    double nearest = 1e18;
    int own_x = 0, own_z = 0;
    double mid_x = 0, mid_z = 0;
    for (int kz = cz - 1; kz <= cz + 1; ++kz) {
        for (int kx = cx - 1; kx <= cx + 1; ++kx) {
            const double px = (kx + unit_at(seed, kx, 1, kz)) * kPatch, pz = (kz + unit_at(seed, kx, 2, kz)) * kPatch;
            if (const double d = (px - bx) * (px - bx) + (pz - bz) * (pz - bz); d < nearest) {
                nearest = d;
                own_x = kx;
                own_z = kz;
                mid_x = px;
                mid_z = pz;
            }
        }
    }
    const double pick = unit_at(seed, own_x, 3, own_z);
    const double line = height + 16 * (noise2(seed ^ 5, x / 30, z / 30) - 0.5);
    if (line > kTreeLine) {
        return Wood::open;
    }
    if (warmth < kColdFrom) {
        return pick < 0.4 ? Wood::dark_spruce : pick < 0.65 ? Wood::pine : pick < 0.76 ? Wood::birch : pick < 0.88 ? Wood::moor : Wood::open;
    }
    if (line > 118) {
        return pick < 0.38 ? Wood::pine : pick < 0.66 ? Wood::dark_spruce : pick < 0.8 ? Wood::heath : Wood::open;
    }
    // Warm pockets lie where dry country is not far.
    constexpr double kWarmPocket = 0.51;
    const bool warm = atlas.warmth(mid_x, mid_z) > kWarmPocket;
    if (warm && pick < 0.6) {
        return pick < 0.36 ? Wood::jungle : Wood::bamboo;
    }
    return pick < 0.2    ? Wood::oak
           : pick < 0.35 ? Wood::beech
           : pick < 0.47 ? Wood::birch
           : pick < 0.6  ? Wood::autumn
           : pick < 0.69 ? Wood::blossom
           : pick < 0.76 ? Wood::pine
           : pick < 0.83 ? Wood::heath
           : pick < 0.87 ? Wood::moor
                         : Wood::meadow;
}

Map<Wood> plant_woods(Wild& wild) { return Planter(wild).plant(); }

}  // namespace nature

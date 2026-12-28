#include "aussie/bush.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <string>

#include "aussie/area.hpp"
#include "aussie/plants.hpp"

namespace aussie {

namespace {

constexpr int kTreeCell = 7, kShrubCell = 5;
constexpr double kBushFrom = 0.47;  // of woods()
constexpr int kFarFromWater = 40;

// What kind of country a place is. Depends on nothing but the place, its height and the seed.
struct Country {
    double woods, dry;
    double burnt;  // 0 to 1
    double wet;    // gullies of the ranges, 0 to 1
};
Country country_at(double x, double z, double height) {
    Country c{woods(x, z), dryness(x, z), 0, 0};
    c.burnt = smoothstep(0.7, 0.76, noise2(0xb1, x / 130, z / 130)) * smoothstep(kBushFrom - 0.02, kBushFrom + 0.05, c.woods);
    // Rain falls on the ranges; the cool side of every fold keeps it.
    const double range = smoothstep(84, 104, height) * (1 - smoothstep(0.25, 0.5, c.dry));
    c.wet = range * smoothstep(0.42, 0.58, noise2(0xb2, x / 95, z / 95));
    return c;
}

struct Choice {
    Plant plant;
    double chance;
};

// The tree for one place of the wide grid, and how likely it stands there.
Choice tree_for(const Country& c, double y, double to_water, Rng& rng) {
    if (to_water < 9 && y < 100) {
        return {Plant::red_gum, 0.55};
    }
    if (c.dry > 0.55) {
        const double thick = smoothstep(0.36, 0.52, c.woods);
        return {rng.chance(0.9) ? Plant::mallee : rng.chance(0.5) ? Plant::dead_gum : Plant::ironbark, 0.05 + 0.75 * thick};
    }
    if (y > 150) {
        return {rng.chance(0.93) ? Plant::snow_gum : Plant::dead_gum, y > 185 ? 0.05 : 0.45};
    }
    if (c.woods < kBushFrom) {
        // Paddocks keep a few old trees for shade, and dead ones nobody felled.
        return {rng.chance(0.25) ? Plant::dead_gum : rng.chance(0.5) ? Plant::red_gum : Plant::blue_gum, 0.035};
    }
    const double edge = smoothstep(kBushFrom, kBushFrom + 0.05, c.woods);
    if (c.burnt > 0.5) {
        return {rng.chance(0.85) ? Plant::burnt_gum : Plant::dead_gum, 0.6};
    }
    if (c.wet > 0.5) {
        return {rng.chance(0.62) ? Plant::mountain_ash : Plant::tree_fern, 0.72};
    }
    const double kind = rng.unit(), box = noise2(0xb3, y / 9, c.woods * 40);
    const Plant gum = box > 0.6 && kind < 0.6 ? Plant::ironbark : kind < 0.68 ? Plant::blue_gum : kind < 0.8 ? Plant::ghost_gum : kind < 0.88 ? Plant::dead_gum : kind < 0.94 ? Plant::she_oak : Plant::ironbark;
    return {gum, 0.2 + 0.55 * edge};
}

Choice shrub_for(const Country& c, double y, double to_water, Rng& rng) {
    if (c.dry > 0.55) {
        return {rng.chance(0.4) ? Plant::wattle : Plant::mallee, 0.03};
    }
    if (c.woods < kBushFrom || y > 150) {
        return {to_water < 14 ? Plant::bottlebrush : Plant::wattle, to_water < 14 ? 0.05 : 0.004};
    }
    if (c.wet > 0.5) {
        return {Plant::tree_fern, 0.42};
    }
    if (c.burnt > 0.5) {
        return {Plant::grass_tree, 0.16};  // they flower best after a fire
    }
    const double kind = rng.unit(), wattles = smoothstep(0.55, 0.7, noise2(0xb4, y / 5, c.woods * 30));
    return {kind < 0.35 + 0.4 * wattles ? Plant::wattle : kind < 0.72 ? Plant::grass_tree : kind < 0.86 ? Plant::banksia : Plant::bottlebrush, 0.09 + 0.12 * wattles};
}

double from_pond(const Pond& pond, double x, double z) {
    const double ox = x - pond.x, oz = z - pond.z;
    const double wobble = 2.4 * (noise2(0xb5, x / 6.5, z / 6.5) - 0.5);
    if (!pond.bent) {
        return std::hypot(ox, oz) - pond.radius + wobble;
    }
    // Part of a ring: how far from the line along its middle.
    const double ring = pond.radius * 1.9, angle = std::remainder(std::atan2(oz, ox) - pond.turn, 2 * std::numbers::pi);
    constexpr double kHalf = 1.15;  // of the arc, in radians
    const double held = std::clamp(angle, -kHalf, kHalf) + pond.turn;
    const double thick = pond.radius * 0.52 * (1.1 - 0.5 * std::abs(angle) / kHalf);
    return std::hypot(ox - std::cos(held) * ring, oz - std::sin(held) * ring) - std::max(1.5, thick) + wobble;
}
double reach_of(const Pond& pond) { return pond.radius * (pond.bent ? 2.6 : 1) + 12; }

// Steps to the nearest water at the surface, up to kFarFromWater.
Map<unsigned char> distance_to_water(const World& w, const Map<float>& height, BlockId water) {
    Map<unsigned char> steps(kFarFromWater);
    std::vector<std::pair<int, int>> edge;
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const int y = static_cast<int>(height(x, z));
            bool wet = w.get(w.x0() + x, std::max(y + 1, sea_level), w.z0() + z) == water && y > 58;
            wet = wet || w.get(w.x0() + x, y + 1, w.z0() + z) == water;
            if (wet) {
                steps(x, z) = 0;
                edge.emplace_back(x, z);
            }
        }
    }
    for (unsigned char step = 1; step < kFarFromWater && !edge.empty(); ++step) {
        std::vector<std::pair<int, int>> next;
        for (const auto& [x, z] : edge) {
            for (const Dir d : all_dirs) {
                const int nx = x + dx(d), nz = z + dz(d);
                if (Map<int>::inside(nx, nz) && steps(nx, nz) > step) {
                    steps(nx, nz) = step;
                    next.emplace_back(nx, nz);
                }
            }
        }
        edge = std::move(next);
    }
    return steps;
}

void lay_boulders(World& w, const Map<float>& height, const FreeColumn& is_free) {
    const Mix granite = w.mix({{"granite", 5}, {"polished_granite", 1}, {"stone", 2}, {"andesite", 2}});
    const BlockId moss = w.id("moss_carpet");
    constexpr int kCell = 34, kEdge = 10;
    for (int cz = 0; cz + kCell <= region_size; cz += kCell) {
        for (int cx = 0; cx + kCell <= region_size; cx += kCell) {
            Rng rng(hash_at(0xb6, w.x0() + cx, 0, w.z0() + cz));
            const int x = cx + rng.pick(8, kCell - 8), z = cz + rng.pick(8, kCell - 8);
            const double y = height(x, z);
            // Tors crown the hills and lie about in the dry country.
            const double likely = 0.1 + 0.3 * smoothstep(80, 110, y);
            if (x < kEdge || z < kEdge || x > region_size - kEdge || z > region_size - kEdge || !rng.chance(likely) || y < 67 || !here(w.x0() + x, w.z0() + z)) {
                continue;
            }
            const int stones = rng.pick(2, 5);
            for (int i = 0; i < stones; ++i) {
                const int sx = x + rng.pick(-5, 5), sz = z + rng.pick(-5, 5);
                const double r = i == 0 ? rng.range(2, 3.8) : rng.range(1, 2.2), flat = rng.range(0.6, 1.1);
                if (!Map<int>::inside(sx - 5, sz - 5) || !Map<int>::inside(sx + 5, sz + 5) || !is_free(sx, sz)) {
                    continue;
                }
                const int ground = static_cast<int>(height(sx, sz));
                for (int oy = -2; oy <= 5; ++oy) {
                    for (int oz = -4; oz <= 4; ++oz) {
                        for (int ox = -4; ox <= 4; ++ox) {
                            const double d = std::hypot(ox, oz, (oy - 0.4 * r) / flat);
                            if (d < r + 0.35 * noise3(0xb7, (sx + ox) * 0.7, oy * 0.7, (sz + oz) * 0.7) && is_free(sx + ox, sz + oz)) {
                                const int gx = w.x0() + sx + ox, gz = w.z0() + sz + oz;
                                w.set(gx, ground + oy, gz, granite.at(gx, ground + oy, gz));
                                if (w.get(gx, ground + oy + 1, gz) == air && unit_at(0xb8, gx, oy, gz) < 0.1) {
                                    w.set(gx, ground + oy + 1, gz, moss);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

}  // namespace

bool touches(int x0, int z0) {
    for (int z = 0; z <= region_size; z += region_size / 8) {
        for (int x = 0; x <= region_size; x += region_size / 8) {
            if (share(x0 + x, z0 + z) > 0) {
                return true;
            }
        }
    }
    return false;
}

std::vector<Pond> dig_ponds(const World& w, const Atlas& atlas, Map<float>& height, const FreeColumn& is_free) {
    std::vector<Pond> found;
    Rng rng(hash_at(stream_seed(atlas.seed(), "ponds"), w.x0(), 0, w.z0()));
    constexpr int kTries = 90, kMost = 4;
    constexpr double kUneven = 8;
    for (int i = 0; i < kTries && static_cast<int>(found.size()) < kMost; ++i) {
        Pond pond{rng.pick(kBorderland, region_size - kBorderland), rng.pick(kBorderland, region_size - kBorderland), rng.range(6, 10), rng.range(0, 2 * std::numbers::pi), rng.chance(0.55), 0};
        const int all = static_cast<int>(reach_of(pond)) + 1;
        double low = 1e9, high = -1e9, sum = 0;
        int count = 0;
        bool good = here(w.x0() + pond.x, w.z0() + pond.z);
        for (int oz = -all; oz <= all && good; oz += 3) {
            for (int ox = -all; ox <= all && good; ox += 3) {
                const int x = pond.x + ox, z = pond.z + oz;
                if (from_pond(pond, x, z) > 11) {
                    continue;
                }
                good = x >= kBorderland && z >= kBorderland && x < region_size - kBorderland && z < region_size - kBorderland && is_free(x, z);
                if (good) {
                    const double h = height(x, z);
                    low = std::min(low, h);
                    high = std::max(high, h);
                    sum += h;
                    ++count;
                }
            }
        }
        const bool apart = std::ranges::none_of(found, [&](const Pond& o) { return std::hypot(o.x - pond.x, o.z - pond.z) < 100; });
        if (!good || !apart || low < sea_level + 4 || high - low > kUneven) {
            continue;
        }
        pond.y = static_cast<int>(sum / count);
        for (int oz = -all; oz <= all; ++oz) {
            for (int ox = -all; ox <= all; ++ox) {
                const int x = pond.x + ox, z = pond.z + oz;
                const double edge = from_pond(pond, x, z);
                if (edge < 11) {
                    float& h = height(x, z);
                    h = static_cast<float>(lerp(h, pond.y + 0.5 - (edge < 0 ? std::min(4.0, 1 - edge * 0.8) : 0), smoothstep(11, 3, edge)));
                }
            }
        }
        found.push_back(pond);
    }
    return found;
}

void dress_ground(World& w, const Map<float>& height, const Map<unsigned char>& used, const std::vector<Pond>& ponds) {
    const BlockId grass = w.id("grass_block[snowy=false]"), podzol = w.id("podzol[snowy=false]"), moss = w.id("moss_block"), coarse = w.id("coarse_dirt");
    const BlockId sand = w.id("sand"), packed = w.id("packed_mud"), dirt = w.id("dirt"), water = w.id("water[level=0]"), mud = w.id("mud"), clay = w.id("clay");
    const Mix paddock = w.mix({{"grass_block[snowy=false]", 24}, {"coarse_dirt", 1}});
    const Mix bush = w.mix({{"grass_block[snowy=false]", 9}, {"podzol[snowy=false]", 3}, {"coarse_dirt", 2}, {"rooted_dirt", 1}});
    const Mix wet = w.mix({{"podzol[snowy=false]", 4}, {"grass_block[snowy=false]", 3}, {"moss_block", 2}});
    const Mix burnt = w.mix({{"coarse_dirt", 4}, {"grass_block[snowy=false]", 4}, {"podzol[snowy=false]", 2}, {"soul_soil", 1}});
    const Mix red = w.mix({{"red_sand", 5}, {"coarse_dirt", 3}, {"packed_mud", 2}, {"grass_block[snowy=false]", 3}});
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const int gx = w.x0() + x, gz = w.z0() + z, y = static_cast<int>(height(x, z));
            const BlockId top = w.get(gx, y, gz);
            const bool soil = top == grass || top == podzol || top == moss || top == coarse || top == packed || (top == sand && y > sea_level + 7);
            if (!soil || used(x, z) != 0 || !here(gx, gz)) {
                continue;
            }
            const Country c = country_at(gx, gz, height(x, z));
            const double ragged = 0.16 * (unit_at(0xb9, gx, 0, gz) - 0.5);
            const Mix& what = c.dry + 0.25 * (noise2(0xa059, gx / 37.0, gz / 37.0) - 0.5) + ragged > 0.55 ? red
                              : c.burnt + ragged > 0.5                                                     ? burnt
                              : c.wet + ragged > 0.5                                                       ? wet
                              : c.woods + 0.3 * ragged > kBushFrom                                         ? bush
                                                                                                           : paddock;
            w.set(gx, y, gz, what.at(gx, y, gz));
            w.set(gx, y - 1, gz, dirt);
        }
    }
    for (const Pond& pond : ponds) {
        const int all = static_cast<int>(reach_of(pond)) + 1;
        for (int z = std::max(0, pond.z - all); z <= std::min(region_size - 1, pond.z + all); ++z) {
            for (int x = std::max(0, pond.x - all); x <= std::min(region_size - 1, pond.x + all); ++x) {
                const double edge = from_pond(pond, x, z);
                const int gx = w.x0() + x, gz = w.z0() + z, y = static_cast<int>(height(x, z));
                if (edge >= 2.5) {
                    continue;
                }
                const double roll = unit_at(0xba, gx, 1, gz);
                if (y < pond.y && edge < 1) {
                    w.set(gx, y, gz, roll < 0.6 ? mud : clay);
                    for (int k = y + 1; k <= pond.y; ++k) {
                        w.set(gx, k, gz, water);
                    }
                } else if (y == pond.y && roll < 0.6) {
                    w.set(gx, y, gz, roll < 0.35 ? packed : coarse);  // trampled by whoever comes to drink
                }
            }
        }
    }
}

Map<unsigned char> keep_european_plants_out(const World& w, const Map<unsigned char>& used) {
    Map<unsigned char> out = used;
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            if (here(w.x0() + x, w.z0() + z)) {
                out(x, z) = 1;
            }
        }
    }
    return out;
}

void grow_bush(World& w, const Atlas& atlas, const Map<float>& height, const Map<unsigned char>& used, const FreeColumn& is_free,
               const std::vector<std::shared_ptr<const Highway>>& roads) {
    const BlockId grass_block = w.id("grass_block[snowy=false]"), podzol = w.id("podzol[snowy=false]"), moss = w.id("moss_block"), coarse = w.id("coarse_dirt");
    const BlockId rooted = w.id("rooted_dirt"), red_sand = w.id("red_sand"), packed = w.id("packed_mud"), water = w.id("water[level=0]"), soul = w.id("soul_soil");
    const auto fertile = [&](BlockId id) { return id == grass_block || id == podzol || id == moss || id == coarse || id == rooted || id == red_sand || id == packed || id == soul; };
    lay_boulders(w, height, is_free);
    const Map<unsigned char> to_water = distance_to_water(w, height, water);
    const bool city_near[4] = {atlas.city(w.x0() / region_size, w.z0() / region_size - 1).has_value(), atlas.city(w.x0() / region_size + 1, w.z0() / region_size).has_value(),
                               atlas.city(w.x0() / region_size, w.z0() / region_size + 1).has_value(), atlas.city(w.x0() / region_size - 1, w.z0() / region_size).has_value()};
    // Near a border both regions decide about the same tree, so they may use only what both of them know.
    const auto both_agree = [&](int x, int z) {
        const int gx = w.x0() + x, gz = w.z0() + z;
        if ((z < kBorderland && city_near[0]) || (x >= region_size - kBorderland && city_near[1]) || (z >= region_size - kBorderland && city_near[2]) || (x < kBorderland && city_near[3])) {
            return false;
        }
        constexpr double kBank = 34;  // beside a road the land is shaped to meet it
        for (const auto& road : roads) {
            const double room = half_width_of(road->kind) + (road->kind == RoadKind::path || road->kind == RoadKind::dirt ? 14 : kBank);
            if (gx < road->x0 || gx > road->x1 || gz < road->z0 || gz > road->z1) {
                continue;
            }
            for (std::size_t i = 0; i < road->points.size(); i += 4) {
                if (std::hypot(road->points[i].x - gx, road->points[i].z - gz) < room + 2) {
                    return false;
                }
            }
        }
        return true;
    };
    const auto plant_grid = [&](int cell, std::uint64_t seed, auto choose) {
        const auto down = [&](int v) { return static_cast<int>(std::floor(static_cast<double>(v) / cell)); };
        constexpr int kFarthestReach = 12;
        for (int cz = down(w.z0() - kFarthestReach); cz <= down(w.z0() + region_size + kFarthestReach); ++cz) {
            for (int cx = down(w.x0() - kFarthestReach); cx <= down(w.x0() + region_size + kFarthestReach); ++cx) {
                Rng rng(hash_at(seed, cx, 0, cz));
                const int gx = cx * cell + rng.pick(0, cell - 1), gz = cz * cell + rng.pick(0, cell - 1), x = gx - w.x0(), z = gz - w.z0();
                const double roll = rng.unit();
                const bool inside = Map<int>::inside(x, z);
                const bool on_border = x < kFarthestReach || z < kFarthestReach || x >= region_size - kFarthestReach || z >= region_size - kFarthestReach;
                if (!here(gx, gz)) {
                    continue;
                }
                const double ground = on_border ? atlas.ground(gx + 0.5, gz + 0.5) : static_cast<double>(height(x, z));
                const Country c = country_at(gx, gz, ground);
                const double near_water = on_border ? kFarFromWater : to_water(x, z);
                const Choice choice = choose(c, ground, near_water, rng);
                if (roll >= choice.chance || ground < sea_level + 3.5) {
                    continue;
                }
                const int y = static_cast<int>(ground);
                if (on_border) {
                    // Steep ground may show rock on one side only, so ask the atlas for that as well.
                    const double fall = std::max(std::abs(atlas.ground(gx + 1.5, gz + 0.5) - ground), std::abs(atlas.ground(gx + 0.5, gz + 1.5) - ground));
                    if (fall > 1.5 || ground < 72 || !both_agree(x, z)) {
                        continue;
                    }
                } else if (!inside || !is_free(x, z) || !fertile(w.get(gx, y, gz)) || w.get(gx, y + 1, gz) != air || w.get(gx, y + 5, gz) != air) {
                    continue;
                }
                grow(w, gx, y + 1, gz, choice.plant, Rng(rng.bits()));
            }
        }
    };
    plant_grid(kTreeCell, stream_seed(atlas.seed(), "gums"), tree_for);
    plant_grid(kShrubCell, stream_seed(atlas.seed(), "shrubs"), shrub_for);

    // Fallen trunks, silver and hollow.
    const BlockId along_x = w.id("stripped_poplar_log[axis=x]"), along_z = w.id("stripped_poplar_log[axis=z]");
    constexpr int kLogCell = 24;
    for (int cz = 0; cz + kLogCell <= region_size; cz += kLogCell) {
        for (int cx = 0; cx + kLogCell <= region_size; cx += kLogCell) {
            Rng rng(hash_at(0xbc, w.x0() + cx, 0, w.z0() + cz));
            const int x = cx + rng.pick(4, 12), z = cz + rng.pick(4, 12), length = rng.pick(4, 9), y = static_cast<int>(height(x, z));
            const bool lies_x = rng.chance(0.5);
            bool good = rng.chance(woods(w.x0() + x, w.z0() + z) > kBushFrom ? 0.7 : 0.12) && here(w.x0() + x, w.z0() + z);
            const auto at = [&](int i) { return std::pair{x + (lies_x ? i : 0), z + (lies_x ? 0 : i)}; };
            for (int i = 0; i < length && good; ++i) {
                const auto [px, pz] = at(i);
                good = is_free(px, pz) && static_cast<int>(height(px, pz)) == y && w.get(w.x0() + px, y + 1, w.z0() + pz) == air && fertile(w.get(w.x0() + px, y, w.z0() + pz));
            }
            for (int i = 0; i < length && good; ++i) {
                const auto [px, pz] = at(i);
                w.set(w.x0() + px, y + 1, w.z0() + pz, lies_x ? along_x : along_z);
            }
        }
    }

    const BlockId short_grass = w.id("short_grass"), fern = w.id("fern"), dry_short = w.id("short_dry_grass"), dry_tall = w.id("tall_dry_grass"), bush = w.id("bush");
    const BlockId fern_low = w.id("large_fern[half=lower]"), fern_high = w.id("large_fern[half=upper]"), cane = w.id("sugar_cane[age=0]");
    const std::array flowers{w.id("azure_bluet"), w.id("dandelion"), w.id("oxeye_daisy"), w.id("allium"), w.id("orange_tulip")};
    std::vector<BlockId> litter;
    for (const Dir d : all_dirs) {
        for (int n = 1; n <= 4; ++n) {
            litter.push_back(w.id("leaf_litter[facing=" + std::string(name_of(d)) + ",segment_amount=" + std::to_string(n) + "]"));
        }
    }
    const auto dry_bed = [&](BlockId id) { return id == grass_block || id == coarse || id == podzol || id == rooted || id == red_sand || id == moss; };
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const int gx = w.x0() + x, gz = w.z0() + z, y = static_cast<int>(height(x, z));
            const BlockId under = w.get(gx, y, gz);
            if (used(x, z) != 0 || w.get(gx, y + 1, gz) != air || !fertile(under) || !here(gx, gz) || !is_free(x, z)) {
                continue;
            }
            const Country c = country_at(gx, gz, height(x, z));
            const double roll = unit_at(0xbd, gx, y, gz), tuft = noise2(0xbe, gx / 7.0, gz / 7.0);
            const bool soil = under == grass_block || under == podzol || under == moss || under == coarse || under == rooted;
            const auto two_high = [&] {
                if (w.get(gx, y + 2, gz) == air) {
                    w.set(gx, y + 1, gz, fern_low);
                    w.set(gx, y + 2, gz, fern_high);
                }
            };
            if (to_water(x, z) == 1 && y >= sea_level + 1 && soil && roll < 0.3 && w.get(gx, y + 2, gz) == air && w.get(gx, y + 3, gz) == air) {
                for (int k = 1; k <= 3; ++k) {
                    w.set(gx, y + k, gz, cane);  // reeds, at their full height
                }
            } else if (to_water(x, z) < 5 && soil && roll < 0.5) {
                w.set(gx, y + 1, gz, roll < 0.1 ? fern : short_grass);
            } else if (c.dry > 0.55) {
                if (roll < 0.22 && dry_bed(under)) {
                    w.set(gx, y + 1, gz, roll < 0.1 ? dry_tall : dry_short);
                } else if (roll > 0.992 && soil) {
                    w.set(gx, y + 1, gz, bush);
                }
            } else if (c.wet > 0.5 && soil) {
                if (roll < 0.3) {
                    w.set(gx, y + 1, gz, fern);
                } else if (roll < 0.42) {
                    two_high();
                }
            } else if (c.burnt > 0.5 && soil) {
                if (roll < 0.25) {
                    w.set(gx, y + 1, gz, roll < 0.12 ? fern : short_grass);  // the first green after the fire
                }
            } else if (c.woods > kBushFrom && soil) {
                if (roll < 0.1) {
                    w.set(gx, y + 1, gz, dry_tall);
                } else if (roll < 0.2) {
                    w.set(gx, y + 1, gz, dry_short);
                } else if (roll < 0.29) {
                    w.set(gx, y + 1, gz, fern);
                } else if (roll < 0.34) {
                    w.set(gx, y + 1, gz, short_grass);
                } else if (roll < 0.5) {
                    w.set(gx, y + 1, gz, litter[hash_at(0xbf, gx, 0, gz) % litter.size()]);
                } else if (roll > 0.99) {
                    w.set(gx, y + 1, gz, flowers[hash_at(0xc0, gx / 9, 0, gz / 9) % flowers.size()]);
                }
            } else if (soil && roll < 0.2 + 0.7 * smoothstep(0.35, 0.7, tuft)) {
                // Paddock grass stands in waves, straw-dry on top.
                w.set(gx, y + 1, gz, roll < 0.12 ? short_grass : roll < 0.22 + 0.25 * tuft ? dry_tall : dry_short);
            }
        }
    }
}

}  // namespace aussie

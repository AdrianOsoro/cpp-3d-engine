#include "country/surface.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include "core/block_state.hpp"
#include "country/nature.hpp"
#include "country/relief.hpp"

namespace {

constexpr double kBeachTop = 67.4;  // sand reaches about this high where the coast is sandy

int floor_mod(double v, int n) { return (static_cast<int>(std::floor(v)) % n + n) % n; }

// Tongues and islands of one climate reach into the other, down to single blocks.
double roughened(std::uint64_t noise, int gx, int gz, double warm) {
    return warm + 0.075 * (fbm2(noise, gx / 30.0, gz / 30.0, 3) - 0.5) + 0.018 * (unit_at(noise, gx, 0, gz) - 0.5);
}

// The snow on high mountains ends in tongues and patches, not in a line.
double snow_line(std::uint64_t noise, int gx, int gz) {
    return 160 + 26 * noise2(noise ^ 3, gx / 26.0, gz / 26.0) + 14 * noise2(noise ^ 13, gx / 6.0, gz / 6.0) + 7 * unit_at(noise, gx, 13, gz);
}

bool is_lit(const BlockState& state) {
    if (state.name.contains("campfire") || state.name.contains("candle")) {
        return state.get("lit", "true") == "true";
    }
    return state.name.contains("lantern") || state.name.contains("torch") || state.name == "glowstone" || state.name == "end_rod" || state.name == "lava" ||
           state.name == "shroomlight" || state.name == "fire" || state.name.contains("froglight");
}

}  // namespace

double rough_warmth(const Atlas& atlas, int x, int z) { return roughened(stream_seed(atlas.seed(), "weather"), x, z, atlas.warmth(x + 0.5, z + 0.5)); }

Weather weather_of(const Atlas& atlas, int x0, int z0) {
    Weather w;
    const std::uint64_t noise = stream_seed(atlas.seed(), "weather");
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const int gx = x0 + x, gz = z0 + z;
            const double warm = atlas.warmth(gx + 0.5, gz + 0.5);
            w.warmth(x, z) = static_cast<float>(warm);
            w.rough(x, z) = static_cast<float>(roughened(noise, gx, gz, warm));
        }
    }
    return w;
}

void lay_ground(World& w, const Atlas& atlas, const Weather& weather, const Map<float>& height, const Map<unsigned char>& used, const nature::Strata& strata) {
    const std::uint64_t noise = stream_seed(atlas.seed(), "country ground");
    const BlockId bedrock = w.id("bedrock"), stone = w.id("stone"), dirt = w.id("dirt"), snow = w.id("snow_block"), sandstone = w.id("sandstone");
    const BlockId red_sandstone = w.id("red_sandstone"), water = w.id("water[level=0]"), clay = w.id("clay");
    const Mix soil = w.mix({{"grass_block[snowy=false]", 14}, {"moss_block", 1}, {"coarse_dirt", 1}});
    const Mix cold_soil = w.mix({{"grass_block[snowy=false]", 8}, {"podzol[snowy=false]", 3}, {"coarse_dirt", 1}});
    const Mix dry_grass = w.mix({{"grass_block[snowy=false]", 6}, {"coarse_dirt", 3}, {"sand", 1}, {"packed_mud", 1}});
    const Mix desert = w.mix({{"sand", 14}, {"smooth_sandstone", 1}});
    const Mix red_desert = w.mix({{"red_sand", 12}, {"orange_terracotta", 1}, {"terracotta", 1}});
    const Mix sand = w.mix({{"sand", 1}});
    const Mix wet_sand = w.mix({{"sand", 5}, {"sandstone", 3}, {"packed_mud", 1}});
    const Mix shingle = w.mix({{"gravel", 5}, {"cobblestone", 1}, {"andesite", 2}, {"stone", 1}});
    const Mix cold_shore = w.mix({{"gravel", 4}, {"snow_block", 3}, {"stone", 1}});
    const Mix sea_cliff = w.mix({{"stone", 5}, {"andesite", 2}, {"cobblestone", 2}, {"mossy_cobblestone", 1}, {"tuff", 1}});
    const Mix chalk = w.mix({{"calcite", 5}, {"diorite", 2}, {"polished_diorite", 1}});
    const std::array bands{w.id("terracotta"), w.id("orange_terracotta"), w.id("red_sandstone"), w.id("yellow_terracotta"),
                           w.id("brown_terracotta"), w.id("red_sandstone"), w.id("white_terracotta"), w.id("orange_terracotta")};
    const Mix wall = w.mix({{"cobblestone", 4}, {"stone_bricks", 2}, {"mossy_cobblestone", 1}, {"andesite", 1}});
    const Mix sandy_bed = w.mix({{"sand", 12}, {"gravel", 1}});
    const Mix stony_bed = w.mix({{"gravel", 5}, {"stone", 2}, {"andesite", 2}, {"cobblestone", 1}, {"mossy_cobblestone", 1}});
    const Mix deep_bed = w.mix({{"gravel", 6}, {"tuff", 2}, {"stone", 1}});
    const auto top = [&](int x, int z) { return static_cast<int>(height(x, z)); };
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const int gx = w.x0() + x, gz = w.z0() + z, y1 = top(x, z);
            int lowest = y1;
            for (const Dir d : all_dirs) {
                if (Map<int>::inside(x + dx(d), z + dz(d))) {
                    lowest = std::min(lowest, top(x + dx(d), z + dz(d)));
                }
            }
            const double warm = weather.rough(x, z), h = height(x, z);
            const bool dry = warm > kDryFrom, cold = warm < kColdFrom;
            const double sandy = y1 < 80 ? sandiness(atlas.seed(), gx, gz) : 0;
            const bool white_cliffs = y1 < 100 && sandy < 0.5 && noise2(noise ^ 8, gx / 420.0, gz / 420.0) > 0.6;
            const bool steep = y1 - lowest > (dry ? 1 : 2);
            for (int y = bottom_y; y <= y1; ++y) {
                BlockId block = stone;
                if (y == bottom_y) {
                    block = bedrock;
                } else if (y >= lowest - 3) {
                    if (dry) {
                        block = bands[static_cast<std::size_t>(floor_mod(y / 2.4 + 1.5 * noise2(noise, gx / 40.0, gz / 40.0), static_cast<int>(bands.size())))];
                    } else {
                        block = white_cliffs ? chalk.at(gx, y, gz) : y1 < 82 ? sea_cliff.at(gx, y, gz) : strata.at(gx, y, gz);
                    }
                }
                w.set(gx, y, gz, block);
            }
            const auto cover = [&](int deep, BlockId below, const Mix& what) {
                for (int y = y1 - deep; y < y1; ++y) {
                    w.set(gx, y, gz, below);
                }
                w.set(gx, y1, gz, what.at(gx, y1, gz));
            };
            const double beach_top = kBeachTop + 2.2 * (noise2(noise ^ 10, gx / 12.0, gz / 12.0) - 0.5) - 5.2 * (1 - sandy) + (dry ? 1 : 0);
            if (y1 < sea_level) {
                const double stony = fbm2(noise ^ 6, gx / 48.0, gz / 48.0, 3) + 0.25 * (0.6 - sandy);
                const bool deep = sea_level - y1 > 15 + 8 * noise2(noise ^ 7, gx / 30.0, gz / 30.0);
                const Mix& bed = steep ? sea_cliff : deep ? deep_bed : stony > 0.6 ? stony_bed : sandy_bed;
                for (int y = std::max(bottom_y + 1, y1 - 2); y <= y1; ++y) {
                    w.set(gx, y, gz, bed.at(gx, y, gz));
                }
                if (!steep && !deep && noise2(noise ^ 9, gx / 13.0, gz / 13.0) > 0.86) {
                    w.set(gx, y1, gz, clay);
                }
                for (int y = y1 + 1; y <= sea_level; ++y) {
                    w.set(gx, y, gz, water);
                }
            } else if (used(x, z) != 0 && y1 - lowest >= 2) {
                for (int y = lowest; y <= y1; ++y) {
                    w.set(gx, y, gz, wall.at(gx, y, gz));
                }
            } else if (h < beach_top && !steep) {
                // On rocky shores only the lowest step is covered, and with shingle.
                if (cold && noise2(noise ^ 11, gx / 9.0, gz / 9.0) > 0.42) {
                    cover(2, stone, cold_shore);
                } else if (sandy < 0.35) {
                    cover(2, stone, shingle);
                } else {
                    cover(3, sandstone, h < sea_level + 0.55 ? wet_sand : sand);
                }
            } else if (!steep) {
                if (y1 > snow_line(noise, gx, gz)) {
                    cover(3, stone, Mix(snow));
                } else if (dry) {
                    const bool red = fbm2(noise ^ 12, gx / 170.0, gz / 170.0, 2) + 0.05 * (unit_at(noise, gx, 1, gz) - 0.5) > 0.52;
                    cover(3, red ? red_sandstone : sandstone, red ? red_desert : desert);
                } else if (warm > kDryFrom - 0.035) {
                    cover(3, dirt, dry_grass);
                } else {
                    cover(3, dirt, warm < kColdFrom + 0.03 ? cold_soil : soil);
                }
            }
        }
    }
}

void furnish_shore(World& w, const Atlas& atlas, const Weather& weather, const Map<float>& height, const Map<unsigned char>& used) {
    const std::uint64_t noise = stream_seed(atlas.seed(), "shore");
    const BlockId sand = w.id("sand"), grass_block = w.id("grass_block[snowy=false]");
    const BlockId dry_short = w.id("short_dry_grass"), dry_tall = w.id("tall_dry_grass"), grass = w.id("short_grass"), bush = w.id("dead_bush");
    const BlockId tall_low = w.id("tall_grass[half=lower]"), tall_high = w.id("tall_grass[half=upper]");
    const std::array shells{w.id("dead_tube_coral_fan[waterlogged=false]"), w.id("dead_bubble_coral_fan[waterlogged=false]"), w.id("dead_horn_coral_fan[waterlogged=false]"),
                            w.id("sea_pickle[pickles=1,waterlogged=false]"), w.id("sea_pickle[pickles=2,waterlogged=false]")};
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const int y = static_cast<int>(height(x, z));
            if (used(x, z) != 0 || y < sea_level || y > 74) {
                continue;
            }
            const int gx = w.x0() + x, gz = w.z0() + z;
            if (w.get(gx, y, gz) != sand || w.get(gx, y + 1, gz) != air || weather.warmth(x, z) > kDryFrom + 0.05 || weather.rough(x, z) < kColdFrom) {
                continue;
            }
            const double h = height(x, z), roll = unit_at(noise, gx, 1, gz);
            // The sea leaves its finds along the line of the last high tide.
            if (std::abs(h - 64.1) < 0.35 && roll < 0.035) {
                w.set(gx, y + 1, gz, shells[hash_at(noise, gx, 2, gz) % shells.size()]);
            } else if (h > 65.2) {
                // Marram grass holds the dunes together, and turf creeps in from behind.
                const double thick = smoothstep(65.2, 67.2, h) * smoothstep(0.35, 0.6, noise2(noise ^ 1, gx / 10.0, gz / 10.0));
                if (roll < thick * 0.3 && h > 66) {
                    w.set(gx, y, gz, grass_block);
                    if (roll < thick * 0.13) {
                        w.set(gx, y + 1, gz, tall_low);
                        w.set(gx, y + 2, gz, tall_high);
                    } else {
                        w.set(gx, y + 1, gz, grass);
                    }
                } else if (roll < thick * 0.62) {
                    w.set(gx, y + 1, gz, roll < thick * 0.45 ? dry_tall : dry_short);
                } else if (roll > 0.997) {
                    w.set(gx, y + 1, gz, bush);
                }
            }
        }
    }
    // Driftwood: a bleached trunk now and then, lying on level sand.
    const BlockId along_x = w.id("stripped_oak_wood[axis=x]"), along_z = w.id("stripped_oak_wood[axis=z]"), stump = w.id("stripped_oak_log[axis=y]");
    constexpr int kCell = 26;
    for (int cz = 0; cz + kCell <= region_size; cz += kCell) {
        for (int cx = 0; cx + kCell <= region_size; cx += kCell) {
            Rng rng(hash_at(noise ^ 2, w.x0() + cx, 0, w.z0() + cz));
            const int x = cx + rng.pick(6, 18), z = cz + rng.pick(6, 18), length = rng.pick(3, 6), y = static_cast<int>(height(x, z));
            const bool lies_x = rng.chance(0.5);
            bool good = rng.chance(0.4) && y >= sea_level && y <= sea_level + 2;
            for (int i = 0; i < length && good; ++i) {
                const int px = x + (lies_x ? i : 0), pz = z + (lies_x ? 0 : i);
                good = used(px, pz) == 0 && static_cast<int>(height(px, pz)) == y && w.get(w.x0() + px, y, w.z0() + pz) == sand;
            }
            for (int i = 0; i < length && good; ++i) {
                w.set(w.x0() + x + (lies_x ? i : 0), y + 1, w.z0() + z + (lies_x ? 0 : i), lies_x ? along_x : along_z);
            }
            if (good && rng.chance(0.5)) {
                w.set(w.x0() + x, y + 2, w.z0() + z, stump);
            }
        }
    }
}

void make_it_last(World& w) {
    const BlockId sand = w.id("sand"), red_sand = w.id("red_sand"), gravel = w.id("gravel"), cactus = w.id("cactus[age=0]");
    const BlockId sandstone = w.id("sandstone"), red_sandstone = w.id("red_sandstone"), andesite = w.id("andesite"), dam = w.id("stone_bricks"), water = w.id("water[level=0]");
    std::vector<bool> wet, touches, needs_sand;
    for (const std::string& text : w.palette().states()) {
        const BlockState state(text);
        wet.push_back(state.name == "water" || state.name.starts_with("kelp") || state.name.ends_with("seagrass") || state.get("waterlogged") == "true");
        needs_sand.push_back(state.name == "cactus" || state.name.ends_with("dry_grass") || state.name == "dead_bush");
        touches.push_back(state.name != "air" && !needs_sand.back());
    }
    constexpr int kDeepestRoad = 14;
    for (int z = w.z0(); z < w.z0() + region_size; ++z) {
        for (int x = w.x0(); x < w.x0() + region_size; ++x) {
            const auto beside = [&](int y, const auto& test) {
                return std::ranges::any_of(all_dirs, [&](Dir d) { return w.inside(x + dx(d), y, z + dz(d)) && test(w.get(x + dx(d), y, z + dz(d))); });
            };
            for (int y = sea_level - kDeepestRoad; y <= sea_level; ++y) {
                if (wet[w.get(x, y, z)] && (w.get(x, y - 1, z) == air || beside(y, [](BlockId id) { return id == air; }))) {
                    w.set(x, y, z, dam);
                    for (int down = y - 1; w.get(x, down, z) != water && wet[w.get(x, down, z)]; --down) {
                        w.set(x, down, z, dam);  // weed cannot live with its top cut off
                    }
                }
            }
            for (int y = bottom_y + 1; y < top_y - 1; ++y) {
                const BlockId id = w.get(x, y, z);
                if (id == sand || id == red_sand || id == gravel) {
                    const BlockId below = w.get(x, y - 1, z);
                    if (below == air || wet[below]) {
                        w.set(x, y, z, id == sand ? sandstone : id == red_sand ? red_sandstone : andesite);
                        for (int up = y + 1; needs_sand[w.get(x, up, z)]; ++up) {
                            w.set(x, up, z, air);
                        }
                    }
                } else if (id == cactus && beside(y, [&](BlockId other) { return touches[other]; })) {
                    for (int up = y; w.get(x, up, z) == cactus; ++up) {
                        w.set(x, up, z, air);
                    }
                }
            }
        }
    }
}

void let_it_snow(World& w, const Atlas& atlas, const Weather& weather) {
    const std::uint64_t noise = stream_seed(atlas.seed(), "snow");
    // Snow lies only on whole blocks of the wild; anything man-made and level, such as a road, has been swept.
    enum class Bed : std::uint8_t { no, yes, grass };
    std::vector<Bed> beds;
    std::vector<BlockId> snowy;
    const std::vector<std::string> states(w.palette().states().begin(), w.palette().states().end());
    for (const std::string& text : states) {
        const BlockState state(text);
        static constexpr std::array<std::string_view, 12> kGround{"dirt", "coarse_dirt", "stone", "andesite", "sand", "moss_block", "cobblestone", "mossy_cobblestone",
                                                                  "gravel", "tuff", "calcite", "diorite"};
        Bed bed = state.ends_with("_leaves") || std::ranges::find(kGround, state.name) != kGround.end() ? Bed::yes : Bed::no;
        if (state.name == "grass_block" || state.name == "podzol") {
            bed = Bed::grass;
        }
        beds.push_back(bed);
        snowy.push_back(bed == Bed::grass ? w.id(state.name + "[snowy=true]") : air);
    }
    // Lamps and fires melt snow and ice round them, so none is laid there and the ice is of the kind that stays.
    const BlockId ice = w.id("ice"), packed_ice = w.id("packed_ice");
    constexpr int kMelts = 4;
    std::vector<bool> shines, doors;
    for (const std::string& text : states) {
        shines.push_back(is_lit(BlockState(text)));
        doors.push_back(BlockState(text).ends_with("_door"));
    }
    std::vector<unsigned char> warmed(static_cast<std::size_t>(region_size) * region_size, 0);
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            for (int y = sea_level - 3; y < top_y; ++y) {
                const BlockId id = w.get(w.x0() + x, y, w.z0() + z);
                if (id == air || id >= shines.size() || !shines[id]) {
                    continue;
                }
                for (int oz = -kMelts; oz <= kMelts; ++oz) {
                    for (int ox = -kMelts; ox <= kMelts; ++ox) {
                        const int left = kMelts - std::abs(ox) - std::abs(oz);
                        if (left < 0 || !Map<int>::inside(x + ox, z + oz)) {
                            continue;
                        }
                        const int gx = w.x0() + x + ox, gz = w.z0() + z + oz;
                        for (int k = -left; k <= left; ++k) {
                            if (w.get(gx, y + k, gz) == ice) {
                                w.set(gx, y + k, gz, packed_ice);
                            }
                            if (w.get(gx, y + k, gz) == air && w.get(gx, y + k - 1, gz) != air) {
                                warmed[static_cast<std::size_t>((z + oz) * region_size + x + ox)] = 1;
                            }
                        }
                    }
                }
            }
        }
    }
    std::array<BlockId, 4> layers{};
    for (std::size_t i = 0; i < layers.size(); ++i) {
        layers[i] = w.id("snow[layers=" + std::to_string(i + 1) + "]");
    }
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            if (weather.rough(x, z) > kColdFrom + 0.012 || warmed[static_cast<std::size_t>(z * region_size + x)] != 0) {
                continue;
            }
            const int gx = w.x0() + x, gz = w.z0() + z;
            int y = top_y - 2;
            while (y > sea_level - 1 && w.get(gx, y, gz) == air) {
                --y;
            }
            const BlockId under = w.get(gx, y, gz);
            if (under >= beds.size() || beds[under] == Bed::no) {
                continue;
            }
            auto deep = static_cast<std::size_t>(clamp01(noise2(noise, gx / 8.0, gz / 8.0) * 1.3 - 0.2) * 3.9);
            for (const Dir d : all_dirs) {
                const BlockId next = w.get(gx + dx(d), y + 1, gz + dz(d));
                if (next < doors.size() && doors[next]) {
                    deep = 0;  // nobody fits through a door from the top of deep snow
                }
            }
            w.set(gx, y + 1, gz, layers[beds[under] == Bed::grass ? deep : deep / 2]);
            if (beds[under] == Bed::grass) {
                w.set(gx, y, gz, snowy[under]);
            }
        }
    }
}

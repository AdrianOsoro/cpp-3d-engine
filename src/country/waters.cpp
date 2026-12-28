#include "country/waters.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "country/relief.hpp"

namespace nature {

namespace {

constexpr std::array<std::pair<int, int>, 8> kAround{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}}};

bool on_ground_road(const RoadLayers& roads, int x, int z) {
    for (const RoadCell* cell : {&roads.freeway(x, z), &roads.rail(x, z), &roads.minor(x, z)}) {
        if (cell->point != nullptr && cell->out <= 0 && cell->point->carried == Carried::ground) {
            return true;
        }
    }
    return false;
}

}  // namespace

int Waters::level_at(const Atlas& atlas, const World& world, int x, int z) const {
    if (Map<int>::inside(x, z)) {
        return wet(x, z) ? level(x, z) : 0;
    }
    const double wx = world.x0() + x + 0.5, wz = world.z0() + z + 0.5;
    const auto here = atlas.rivers().near(wx, wz);
    return here && here->out < 0 && std::floor(atlas.ground(wx, wz)) < here->level ? here->level : 0;
}

Waters lay_out_waters(const Atlas& atlas, int region_x, int region_z, const Map<float>& height) {
    constexpr float kFar = 1000;
    Waters waters;
    waters.bed = height;
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const auto near = atlas.rivers().near(region_x * region_size + x + 0.5, region_z * region_size + z + 0.5);
            waters.out(x, z) = near ? static_cast<float>(near->out) : kFar;
            waters.level(x, z) = near ? static_cast<short>(near->level) : short{0};
            waters.still(x, z) = near && near->still ? 1 : 0;
            waters.wet(x, z) = near && near->out < 0 && static_cast<int>(height(x, z)) < near->level ? 1 : 0;
        }
    }
    return waters;
}

void hold_waters(Map<float>& height, Waters& waters, const RoadLayers& roads, const Atlas& atlas, const World& world) {
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            if (waters.wet(x, z)) {
                if (on_ground_road(roads, x, z)) {
                    waters.wet(x, z) = 0;
                } else {
                    height(x, z) = waters.bed(x, z);
                }
            }
        }
    }
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            if (waters.wet(x, z) || waters.out(x, z) > 12) {
                continue;
            }
            for (const auto& [ox, oz] : kAround) {
                const int level = waters.level_at(atlas, world, x + ox, z + oz);
                if (level > sea_level && height(x, z) < static_cast<float>(level)) {
                    height(x, z) = static_cast<float>(level) + 0.2f;
                }
            }
        }
    }
}

void fill_waters(World& world, const Atlas& atlas, const Map<float>& height, const Waters& waters, const Weather& weather) {
    const std::uint64_t noise = stream_seed(atlas.seed(), "waters");
    const BlockId water = world.id("water[level=0]"), spill = world.id("water[level=1]"), falling = world.id("water[level=8]"), ice = world.id("ice");
    const BlockId dirt = world.id("dirt"), grass = world.id("grass_block[snowy=false]"), sandstone = world.id("sandstone");
    const Mix stony = world.mix({{"gravel", 4}, {"stone", 2}, {"cobblestone", 2}, {"andesite", 2}, {"mossy_cobblestone", 1}});
    const Mix silty = world.mix({{"sand", 3}, {"clay", 2}, {"gravel", 2}, {"mud", 2}});
    const Mix rapids = world.mix({{"mossy_cobblestone", 3}, {"cobblestone", 2}, {"stone", 2}, {"andesite", 1}});
    const Mix pebbles = world.mix({{"gravel", 4}, {"cobblestone", 2}, {"andesite", 1}, {"coarse_dirt", 2}, {"mossy_cobblestone", 1}});
    const Mix muddy = world.mix({{"mud", 2}, {"coarse_dirt", 2}, {"grass_block[snowy=false]", 3}, {"clay", 1}, {"moss_block", 2}});
    const Mix sandy = world.mix({{"sand", 6}, {"gravel", 1}, {"smooth_sandstone", 1}});
    const Mix wall = world.mix({{"stone", 4}, {"mossy_cobblestone", 3}, {"andesite", 2}, {"cobblestone", 2}, {"tuff", 1}});
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const int gx = world.x0() + x, gz = world.z0() + z, top = static_cast<int>(height(x, z));
            const float out = waters.out(x, z);
            if (!waters.wet(x, z)) {
                if (out > 6 || top <= bottom_y + 3) {
                    continue;
                }
                // The bank. Where it stands high it is rock; elsewhere its stuff changes slowly along the river.
                const int above = top - waters.level(x, z);
                const double kind = noise2(noise ^ 1, gx / 21.0, gz / 21.0) + 0.1 * (unit_at(noise, gx, 1, gz) - 0.5);
                const float strip = waters.still(x, z) ? 3.2f : 2.2f;
                if (above > 2) {
                    for (int y = waters.level(x, z) - 1; y < top; ++y) {
                        world.set(gx, y, gz, wall.at(gx, y, gz));
                    }
                } else if (above >= -1 && out < strip + 2.5 * (kind - 0.5)) {
                    const bool dry = weather.rough(x, z) > kDryFrom;
                    const Mix& stuff = dry || kind > 0.62 ? sandy : kind > 0.4 ? muddy : pebbles;
                    world.set(gx, top, gz, stuff.at(gx, top, gz));
                    world.set(gx, top - 1, gz, dry ? sandstone : dirt);
                    if (dry && out < 5 && unit_at(noise, gx, 2, gz) < 0.4) {
                        world.set(gx, top, gz, grass);
                    }
                }
                continue;
            }
            const int level = waters.level(x, z);
            const bool rough = !waters.still(x, z) && noise2(noise ^ 2, gx / 30.0, gz / 30.0) > 0.4;
            for (int y = std::max(bottom_y + 1, top - 2); y <= top; ++y) {
                world.set(gx, y, gz, (rough ? stony : silty).at(gx, y, gz));
            }
            const bool freezes = weather.rough(x, z) < kColdFrom && noise2(noise ^ 3, gx / 19.0, gz / 19.0) + (waters.still(x, z) ? 0.12 : 0) - 0.03 * out > 0.72;
            for (int y = top + 1; y <= level; ++y) {
                world.set(gx, y, gz, y == level && freezes ? ice : water);
            }
        }
    }
    // Falls, in the lower water right in front of each step. These states are the ones the game itself would settle on,
    // so nothing moves when a player digs near them.
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const int gx = world.x0() + x, gz = world.z0() + z;
            const int own = waters.wet(x, z) ? waters.level(x, z) : static_cast<int>(height(x, z)) < sea_level ? sea_level : 0;
            if (own == 0 || waters.out(x, z) > 12) {
                continue;
            }
            int above = 0;
            for (const Dir d : all_dirs) {
                above = std::max(above, waters.level_at(atlas, world, x + dx(d), z + dz(d)));
            }
            if (above == own + 1) {
                world.set(gx, own, gz, rapids.at(gx, own, gz));  // too low for a fall, so stones hold it
                world.set(gx, above, gz, rapids.at(gx, above, gz));
            } else if (above > own) {
                for (int y = own + 1; y < above; ++y) {
                    world.set(gx, y, gz, falling);
                }
                world.set(gx, above, gz, spill);
                world.set(gx, own, gz, water);  // never ice under a fall
            }
        }
    }
}

void dam_waters(World& world, const Map<float>& height, const Waters& waters) {
    const BlockId water = world.id("water[level=0]");
    const Mix wall = world.mix({{"stone", 3}, {"cobblestone", 3}, {"mossy_cobblestone", 2}, {"andesite", 1}});
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            if (!waters.wet(x, z)) {
                continue;
            }
            const int gx = world.x0() + x, gz = world.z0() + z;
            for (int y = static_cast<int>(height(x, z)) + 1; y <= waters.level(x, z); ++y) {
                const bool open = world.get(gx, y - 1, gz) == air || std::ranges::any_of(all_dirs, [&](Dir d) {
                                      return world.inside(gx + dx(d), y, gz + dz(d)) && world.get(gx + dx(d), y, gz + dz(d)) == air;
                                  });
                if (open && world.get(gx, y, gz) == water) {
                    world.set(gx, y, gz, wall.at(gx, y, gz));
                }
            }
        }
    }
}

void dress_waters(World& world, const Atlas& atlas, const Map<float>& height, const Waters& waters, const Weather& weather, const Map<unsigned char>& used) {
    const std::uint64_t noise = stream_seed(atlas.seed(), "water plants");
    const BlockId water = world.id("water[level=0]"), lily = world.id("lily_pad"), seagrass = world.id("seagrass");
    const BlockId tall_low = world.id("tall_seagrass[half=lower]"), tall_high = world.id("tall_seagrass[half=upper]");
    const BlockId cane = world.id("sugar_cane[age=0]"), short_grass = world.id("short_grass"), moss = world.id("moss_carpet"), bush = world.id("bush");
    const BlockId reed_low = world.id("tall_grass[half=lower]"), reed_high = world.id("tall_grass[half=upper]"), fern_low = world.id("large_fern[half=lower]"),
                  fern_high = world.id("large_fern[half=upper]"), fireflies = world.id("firefly_bush"), orchid = world.id("blue_orchid");
    const Mix stone = world.mix({{"mossy_cobblestone", 3}, {"stone", 2}, {"andesite", 2}, {"cobblestone", 1}});
    std::vector<unsigned char> soil;
    for (const std::string& state : world.palette().states()) {
        static constexpr std::array<std::string_view, 7> kSoils{"minecraft:grass_block", "minecraft:sand", "minecraft:mud", "minecraft:moss_block",
                                                                "minecraft:coarse_dirt", "minecraft:dirt", "minecraft:podzol"};
        soil.push_back(std::ranges::contains(kSoils, std::string_view(state).substr(0, state.find('['))) ? 1 : 0);
    }
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const float out = waters.out(x, z);
            if (out > 5 || used(x, z)) {
                continue;
            }
            const int gx = world.x0() + x, gz = world.z0() + z, top = static_cast<int>(height(x, z));
            const double roll = unit_at(noise, gx, 0, gz), patch = noise2(noise ^ 1, gx / 12.0, gz / 12.0);
            const bool cold = weather.rough(x, z) < kColdFrom;
            if (waters.wet(x, z)) {
                const int level = waters.level(x, z), deep = level - top;
                if (world.get(gx, level, gz) != water || world.get(gx, level + 1, gz) != air) {
                    continue;
                }
                bool fall = false;
                for (const auto& [ox, oz] : kAround) {
                    fall |= world.get(gx + ox, level + 1, gz + oz) != air || waters.level_at(atlas, world, x + ox, z + oz) > level;
                }
                const bool calm = waters.still(x, z) || noise2(noise ^ 2, gx / 40.0, gz / 40.0) > 0.6;
                if (!fall && calm && !cold && patch > 0.6 && out > -6 && roll < 0.42) {
                    world.set(gx, level + 1, gz, lily);
                } else if (!calm && deep <= 3 && roll > 0.982) {
                    // A stone in the stream, sometimes just above it.
                    for (int y = top + 1; y <= level + (roll > 0.99 ? 1 : 0); ++y) {
                        world.set(gx, y, gz, stone.at(gx, y, gz));
                    }
                } else if (world.get(gx, top + 1, gz) == water && roll < 0.2 + 0.3 * patch && !cold) {
                    if (deep > 2 && roll < 0.12) {
                        world.set(gx, top + 1, gz, tall_low);
                        world.set(gx, top + 2, gz, tall_high);
                    } else if (deep > 1) {
                        world.set(gx, top + 1, gz, seagrass);
                    }
                }
                continue;
            }
            const BlockId under = world.get(gx, top, gz);
            if (under >= soil.size() || !soil[under] || world.get(gx, top + 1, gz) != air || world.get(gx, top + 2, gz) != air || cold) {
                continue;
            }
            bool wet_foot = false;
            for (const Dir d : all_dirs) {
                wet_foot |= world.get(gx + dx(d), top, gz + dz(d)) == water;
            }
            const auto pair = [&](BlockId low, BlockId high) {
                world.set(gx, top + 1, gz, low);
                world.set(gx, top + 2, gz, high);
            };
            if (wet_foot && patch > 0.52 && roll < 0.75) {
                // As tall as it grows by itself, so it stays as it is.
                for (int y = 1; y <= 3; ++y) {
                    world.set_if_air(gx, top + y, gz, cane);
                }
            } else if (out < 3 && patch > 0.42 && roll < 0.5) {
                roll < 0.36 ? pair(reed_low, reed_high) : pair(fern_low, fern_high);
            } else if (roll < 0.2) {
                world.set(gx, top + 1, gz, short_grass);
            } else if (roll < 0.24) {
                world.set(gx, top + 1, gz, roll < 0.215 ? bush : roll < 0.23 ? fireflies : orchid);
            } else if (roll < 0.29) {
                world.set(gx, top + 1, gz, moss);
            }
        }
    }
}

}  // namespace nature

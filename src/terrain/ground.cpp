#include "terrain/ground.hpp"

#include <algorithm>
#include <cmath>

#include "core/noise.hpp"

namespace {

bool is_town(const CityPlan& plan, int x, int z) {
    const Use use = plan.use(x, z);
    return is_road(use) || use == Use::lot || use == Use::apron || use == Use::landmark || use == Use::wall;
}

}  // namespace

void build_ground(World& world, const CityPlan& plan, std::uint64_t seed) {
    const std::uint64_t noise = stream_seed(seed, "ground");
    const BlockId bedrock = world.id("bedrock");
    const BlockId stone = world.id("stone");
    const BlockId dirt = world.id("dirt");
    const BlockId grass = world.id("grass_block[snowy=false]");
    const BlockId snow = world.id("snow_block");
    const BlockId sand = world.id("sand");
    const BlockId sandstone = world.id("sandstone");
    const BlockId water = world.id("water[level=0]");
    const Mix soil = world.mix({{"grass_block[snowy=false]", 12}, {"moss_block", 1}, {"coarse_dirt", 1}, {"podzol[snowy=false]", 1}});
    const Mix edge = world.mix({{"moss_block", 9}, {"mossy_cobblestone", 1}});
    const Mix scree = world.mix({{"stone", 4}, {"andesite", 3}, {"cobblestone", 2}, {"mossy_cobblestone", 1}, {"moss_block", 1}, {"tuff", 1}});
    const Mix river_bed = world.mix({{"gravel", 4}, {"sand", 2}, {"clay", 1}, {"cobblestone", 1}});
    const Mix sea_bed = world.mix({{"sand", 5}, {"gravel", 2}, {"clay", 1}});
    const Mix rocks[]{
        world.mix({{"stone", 6}, {"andesite", 2}, {"cobblestone", 1}}),
        world.mix({{"andesite", 5}, {"stone", 2}, {"tuff", 1}}),
        world.mix({{"tuff", 5}, {"deepslate", 2}, {"andesite", 1}}),
        world.mix({{"stone", 5}, {"cobblestone", 2}, {"mossy_cobblestone", 1}, {"moss_block", 1}}),
        world.mix({{"deepslate", 4}, {"tuff", 3}, {"cobbled_deepslate", 1}}),
    };
    const Mix masonry_low = world.mix({{"cobblestone", 4}, {"mossy_cobblestone", 3}, {"stone_bricks", 2}, {"andesite", 2}});
    const Mix masonry_high = world.mix({{"stone_bricks", 7}, {"cracked_stone_bricks", 1}, {"mossy_stone_bricks", 1}, {"andesite", 2}, {"stone", 1}});
    const Mix main_paving = world.mix({{"stone_bricks", 4}, {"polished_andesite", 4}, {"andesite", 3}, {"stone", 2}, {"cracked_stone_bricks", 1}});
    const Mix street_paving = world.mix({{"cobblestone", 5}, {"andesite", 3}, {"stone", 2}, {"gravel", 1}, {"mossy_cobblestone", 1}});
    const Mix alley_paving = world.mix({{"packed_mud", 2}, {"coarse_dirt", 3}, {"gravel", 3}, {"cobblestone", 2}, {"mud_bricks", 1}});
    const Mix plaza_paving = world.mix({{"polished_andesite", 4}, {"stone_bricks", 3}, {"smooth_stone", 1}, {"andesite", 2}});
    const Mix quay_paving = world.mix({{"stone_bricks", 5}, {"cobblestone", 2}, {"andesite", 2}, {"cracked_stone_bricks", 1}, {"mossy_stone_bricks", 1}});
    const Mix gutter = world.mix({{"cobbled_deepslate", 3}, {"tuff", 2}, {"mossy_cobblestone", 2}});  // where the rain runs off a street
    const BlockId kerb = world.id("polished_deepslate");
    const BlockId step_main = world.id("stone_brick_slab[type=bottom]");
    const BlockId step_street = world.id("cobblestone_slab[type=bottom]");
    const BlockId step_alley = world.id("mud_brick_slab[type=bottom]");

    const auto ground = [&](int x, int z) { return Map<int>::inside(x, z) ? plan.ground(x, z) : 0; };
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const Use use = plan.use(x, z);
            const int top = std::clamp(plan.ground(x, z), bottom_y + 1, top_y - 1);
            int lowest = top;
            int highest = top;
            bool town_edge = is_town(plan, x, z);
            for (const Dir d : all_dirs) {
                if (Map<int>::inside(x + dx(d), z + dz(d))) {
                    lowest = std::min(lowest, ground(x + dx(d), z + dz(d)));
                    highest = std::max(highest, ground(x + dx(d), z + dz(d)));
                    town_edge |= is_town(plan, x + dx(d), z + dz(d));
                }
            }
            const int drop = top - lowest;
            for (int y = bottom_y; y <= top; ++y) {
                // Rock lies in tilted, wavy bands, so cliffs show layers.
                BlockId block = stone;
                if (y == bottom_y) {
                    block = bedrock;
                } else if (y > lowest - 3) {
                    const double band = y / 7.0 + x * 0.018 - z * 0.011 + 3.2 * noise2(noise, x / 38.0, z / 38.0);
                    block = rocks[static_cast<std::size_t>(static_cast<int>(std::floor(band)) % 5 + 5) % 5].at(x, y, z);
                }
                world.set(x, y, z, block);
            }
            if (town_edge && drop >= 2) {
                // A retaining wall wherever the town makes a step.
                for (int y = lowest - 1; y <= top; ++y) {
                    world.set(x, y, z, (y < lowest + 3 ? masonry_low : masonry_high).at(x, y, z));
                }
            }
            const int surface_water = plan.water(x, z);
            switch (use) {
                case Use::open: {
                    if (town_edge && drop >= 2) {
                        world.set(x, top, z, grass);
                    } else if (top <= sea_level + 2 && z > 380) {
                        for (int y = top - 3; y <= top; ++y) {
                            world.set(x, y, z, y > top - 3 ? sand : sandstone);
                        }
                    } else if (top > 184 + 10 * noise2(noise ^ 3, x / 20.0, z / 20.0) && drop < 4) {
                        world.set(x, top, z, snow);
                    } else if (drop <= 3 && z < 190 && !town_edge && fbm2(noise ^ 7, x / 16.0, z / 16.0, 3) > 0.6) {
                        // Bare rock and scree come through the turf on the mountain.
                        world.set(x, top, z, scree.at(x, top, z));
                    } else if (drop <= 2) {
                        for (int y = top - 3; y < top; ++y) {
                            world.set(x, y, z, dirt);
                        }
                        // Where the ground steps down, moss covers the bare earth at the side.
                        world.set(x, top, z, drop > 0 && unit_at(noise ^ 5, x, top, z) < 0.8 ? edge.at(x, top, z) : soil.at(x, top, z));
                    } else if (drop == 3 && unit_at(noise, x, top, z) < 0.6) {
                        world.set(x, top, z, grass);
                    }
                    break;
                }
                case Use::sea:
                    for (int y = top - 2; y <= top; ++y) {
                        world.set(x, y, z, sea_bed.at(x, y, z));
                    }
                    break;
                case Use::river:
                    for (int y = top - 1; y <= top; ++y) {
                        world.set(x, y, z, river_bed.at(x, y, z));
                    }
                    break;
                case Use::main_road:
                case Use::street:
                case Use::alley:
                case Use::apron: {
                    bool kerbed = false;
                    for (const Dir d : all_dirs) {
                        kerbed |= Map<int>::inside(x + dx(d), z + dz(d)) && !is_road(plan.use(x + dx(d), z + dz(d))) &&
                                plan.use(x + dx(d), z + dz(d)) != Use::apron;
                    }
                    const Mix& paving = use == Use::main_road ? main_paving : use == Use::alley ? alley_paving : street_paving;
                    world.set(x, top, z, use == Use::main_road && kerbed ? kerb : use == Use::street && kerbed ? gutter.at(x, top, z) : paving.at(x, top, z));
                    if (plan.height(x, z) - static_cast<float>(top) >= 0.5f) {
                        world.set(x, top + 1, z, use == Use::main_road ? step_main : use == Use::alley ? step_alley : step_street);
                    }
                    break;
                }
                case Use::plaza:
                    world.set(x, top, z, plaza_paving.at(x, top, z));
                    if (plan.height(x, z) - static_cast<float>(top) >= 0.5f) {
                        world.set(x, top + 1, z, step_main);
                    }
                    break;
                case Use::quay:
                    world.set(x, top, z, quay_paving.at(x, top, z));
                    break;
                default:
                    break;
            }
            for (int y = top + 1; y <= surface_water; ++y) {
                world.set(x, y, z, water);
            }
        }
    }

    // Waterfalls and weirs: fill the face of every step in the river, so the water visibly drops.
    const BlockId falling = world.id("water[level=8]");
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            if (plan.use(x, z) != Use::river) {
                continue;
            }
            for (const Dir d : all_dirs) {
                const int nx = x + dx(d);
                const int nz = z + dz(d);
                if (Map<int>::inside(nx, nz) && plan.use(nx, nz) == Use::river && plan.water(nx, nz) < plan.water(x, z)) {
                    for (int y = plan.water(nx, nz) + 1; y <= plan.water(x, z); ++y) {
                        world.set_if_air(nx, y, nz, falling);
                    }
                }
            }
        }
    }
}

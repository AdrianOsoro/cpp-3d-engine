#include "real/bush/growth.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

#include "aussie/plants.hpp"

namespace real::bush {

namespace {

using aussie::Plant;

BlockId leaves(World& world, std::string_view kind) { return world.id(std::string(kind) + "_leaves[distance=7,persistent=true,waterlogged=false]"); }

// A ragged cushion of leaves.
void tuft(World& world, double x, double y, double z, double wide, double high, const Mix& what, std::uint64_t seed) {
    const int out = static_cast<int>(wide) + 1, up = static_cast<int>(high) + 1, cx = static_cast<int>(std::lround(x)), cy = static_cast<int>(std::lround(y)), cz = static_cast<int>(std::lround(z));
    for (int oy = -up; oy <= up; ++oy) {
        for (int oz = -out; oz <= out; ++oz) {
            for (int ox = -out; ox <= out; ++ox) {
                const double d = (ox * ox + oz * oz) / (wide * wide) + oy * oy / (high * high);
                if (d < 0.65 + 0.5 * unit_at(seed, cx + ox, cy + oy, cz + oz)) {
                    world.set_if_air(cx + ox, cy + oy, cz + oz, what.at(cx + ox, cy + oy, cz + oz));
                }
            }
        }
    }
}

// Coast tea-tree: grey stems that lean away from the sea wind and twist, under a flat dark roof.
void tea_tree(World& world, int x, int y, int z, Rng& rng) {
    const BlockId stem = world.id("poplar_wood[axis=y]");
    const Mix roof({{leaves(world, "dark_oak"), 3}, {leaves(world, "azalea"), 2}, {leaves(world, "pale_oak"), 1}});
    const std::uint64_t seed = rng.bits();
    const int stems = rng.pick(1, 3);
    const double wind = rng.range(-0.5, 0.5);  // the wind comes from the south-west: they lean north-east
    for (int i = 0; i < stems; ++i) {
        const double turn = wind - 0.8 + i * 2.1, lean = rng.range(0.4, 0.9);
        const int tall = rng.pick(2, 4);
        int px = x, pz = z;
        for (int h = 0; h < tall; ++h) {
            world.set(px, y + h, pz, stem);
            const int nx = x + static_cast<int>(std::lround(std::cos(turn) * lean * (h + 1))), nz = z + static_cast<int>(std::lround(std::sin(turn) * lean * (h + 1)));
            if (nx != px) {
                px = nx;
                world.set(px, y + h, pz, stem);
            }
            if (nz != pz) {
                pz = nz;
                world.set(px, y + h, pz, stem);
            }
        }
        tuft(world, px, y + tall, pz, rng.range(1.7, 2.6), 0.9, roof, seed + static_cast<std::uint64_t>(i));
    }
}

void shrub(World& world, int x, int y, int z, Landscape landscape, Rng& rng) {
    const auto pick = [&](std::string_view a, std::string_view b) { return rng.chance(0.5) ? leaves(world, a) : leaves(world, b); };
    BlockId what = air;
    switch (landscape) {
        case Landscape::mallee:
        case Landscape::wheat_plain:
        case Landscape::box_ironbark: what = pick("pale_oak", "acacia"); break;  // saltbush, goldfields grevillea
        case Landscape::snow_gum:
        case Landscape::alpine:
        case Landscape::coast_heath: what = pick("azalea", "spruce"); break;
        case Landscape::mountain_ash:
        case Landscape::alpine_ash:
        case Landscape::foothill_forest: what = pick("dark_oak", "jungle"); break;  // hazel pomaderris, musk daisy-bush
        default: what = pick("azalea", "acacia");
    }
    const bool tall = landscape == Landscape::mountain_ash || landscape == Landscape::foothill_forest;
    tuft(world, x, y + (tall ? 1 : 0), z, rng.range(0.9, tall ? 2.1 : 1.6), tall ? rng.range(1.2, 1.9) : 0.9, Mix(what), rng.bits());
}

void boulder(World& world, int x, int y, int z, Rock rock, Rng& rng) {
    const RockFace face(world, rock);
    const double wide = rng.range(0.8, rock == Rock::granite ? 2.9 : 1.7), long_way = wide * rng.range(0.8, 1.3), high = wide * rng.range(0.6, 0.95);
    const std::uint64_t seed = rng.bits();
    const int out = static_cast<int>(std::max(wide, long_way)) + 1;
    for (int oy = -1; oy <= out; ++oy) {
        for (int oz = -out; oz <= out; ++oz) {
            for (int ox = -out; ox <= out; ++ox) {
                const double d = ox * ox / (wide * wide) + oz * oz / (long_way * long_way) + oy * oy / (high * high);
                // Each block rests on another one of the stone or on the ground.
                if (d < 0.9 + 0.25 * unit_at(seed, ox, oy, oz) && world.get(x + ox, y + oy - 1, z + oz) != air) {
                    world.set(x + ox, y + oy, z + oz, face.at(x + ox, y + oy, z + oz));
                }
            }
        }
    }
}

// Leaves close over the limbs, which would show from above as pale specks, and grey leaves turn green. A few limbs stay bare below.
void close_crown(World& world, int x, int y, int z, int tall, Rng& rng) {
    constexpr int kReach = 11, kLowest = 4, kTrunk = 3;
    const BlockId green = leaves(world, "acacia"), other = leaves(world, "azalea"), high = world.id("birch_leaves[persistent=true]");
    const BlockId grey = world.id("pale_oak_leaves[persistent=true]");  // the name the old plants use
    const auto is_wood = [&world](BlockId block) { return world.palette().states()[block].contains("_wood["); };
    const std::uint64_t seed = rng.bits();
    for (int oz = -kReach; oz <= kReach; ++oz) {
        for (int ox = -kReach; ox <= kReach; ++ox) {
            const int px = x + ox, pz = z + oz;
            if (px < world.x0() || pz < world.z0() || px >= world.x0() + region_size || pz >= world.z0() + region_size) {
                continue;
            }
            for (int h = kLowest; h <= tall; ++h) {
                const int py = y + h;
                const BlockId block = world.get(px, py, pz);
                if (block == air) {
                    continue;
                }
                if (block == grey) {
                    // One in eight stays, for the dusty grey-green that every gum has from afar.
                    const double c = unit_at(seed, px, py, pz);
                    if (c > 0.125) {
                        world.set(px, py, pz, c < 0.65 ? green : high);
                    }
                } else if (world.get(px, py + 1, pz) == air && is_wood(block)) {
                    world.set_if_air(px, py + 1, pz, unit_at(seed, px, py, pz) < 0.7 ? green : other);
                } else if (std::abs(ox) + std::abs(oz) > kTrunk && 2 * h > tall && unit_at(seed, px, py + 1000, pz) < 0.6 && is_wood(block)) {
                    world.set_if_air(px, py - 1, pz, green);
                }
            }
        }
    }
}

// Radiata pine: a straight dark trunk, bare below, whorls of branches above, a point at the top.
void pine(World& world, int x, int y, int z, Rng& rng) {
    const BlockId trunk = world.id("spruce_wood[axis=y]"), dark = leaves(world, "spruce");
    const int tall = rng.pick(17, 23), from = rng.pick(5, 8);
    const std::uint64_t seed = rng.bits();
    for (int h = 0; h < tall; ++h) {
        world.set(x, y + h, z, trunk);
        const double wide = h < from ? 0 : 0.8 + 2.4 * (tall - h) / (tall - from) * (h % 3 == 0 ? 1.0 : 0.72);
        for (int oz = -3; oz <= 3 && h >= from; ++oz) {
            for (int ox = -3; ox <= 3; ++ox) {
                if (std::hypot(ox, oz) < wide && unit_at(seed, ox, h, oz) < 0.88) {
                    world.set_if_air(x + ox, y + h, z + oz, dark);
                }
            }
        }
    }
    world.set_if_air(x, y + tall, z, dark);
    world.set_if_air(x, y + tall + 1, z, dark);
}

// Monterey cypress in a windbreak: a dense dark heap down to the ground that joins its neighbours in the row.
void cypress(World& world, int x, int y, int z, Rng& rng) {
    const double tall = rng.range(8, 12);
    const BlockId trunk = world.id("spruce_wood[axis=y]");
    const Mix dark({{leaves(world, "spruce"), 4}, {leaves(world, "dark_oak"), 2}});
    for (int h = 0; h < tall - 2; ++h) {
        world.set(x, y + h, z, trunk);
    }
    tuft(world, x, y + tall * 0.52, z, rng.range(2.6, 3.4), tall * 0.5, dark, rng.bits());
}

Plant plant_of(Growth what) {
    switch (what) {
        case Growth::ash: return Plant::mountain_ash;
        case Growth::blue_gum: return Plant::blue_gum;
        case Growth::ghost_gum: return Plant::ghost_gum;
        case Growth::red_gum: return Plant::red_gum;
        case Growth::ironbark: return Plant::ironbark;
        case Growth::mallee: return Plant::mallee;
        case Growth::snow_gum: return Plant::snow_gum;
        case Growth::dead_gum: return Plant::dead_gum;
        case Growth::wattle: return Plant::wattle;
        case Growth::banksia: return Plant::banksia;
        case Growth::she_oak: return Plant::she_oak;
        case Growth::tree_fern: return Plant::tree_fern;
        default: return Plant::grass_tree;
    }
}

}  // namespace

int room_of(Growth what) {
    switch (what) {
        case Growth::tea_tree:
        case Growth::pine:
        case Growth::cypress: return 6;
        case Growth::shrub:
        case Growth::boulder: return 4;
        default: return aussie::reach_of(plant_of(what)) + 1;
    }
}

void grow(World& world, int x, int y, int z, Growth what, Landscape landscape, Rock rock, Rng rng) {
    switch (what) {
        case Growth::tea_tree: tea_tree(world, x, y, z, rng); break;
        case Growth::shrub: shrub(world, x, y, z, landscape, rng); break;
        case Growth::boulder: boulder(world, x, y, z, rock, rng); break;
        case Growth::pine: pine(world, x, y, z, rng); break;
        case Growth::cypress: cypress(world, x, y, z, rng); break;
        case Growth::ash:
        case Growth::blue_gum:
        case Growth::red_gum:
        case Growth::ghost_gum:
        case Growth::ironbark:
        case Growth::snow_gum: {
            constexpr int kTallest = 46, kMiddling = 27;
            Rng crown(rng.bits());
            aussie::grow(world, x, y, z, plant_of(what), rng);
            close_crown(world, x, y, z, what == Growth::ash ? kTallest : kMiddling, crown);
            break;
        }
        default: aussie::grow(world, x, y, z, plant_of(what), rng);
    }
}

RockFace::RockFace(World& world, Rock rock) : rock_(rock) {
    switch (rock) {
        case Rock::granite:
            for (const std::string_view name : {"andesite", "stone", "andesite", "stone", "tuff", "andesite", "granite"}) {
                streaks_.push_back(world.id(name));
            }
            break;
        case Rock::basalt: solid_ = world.mix({{"cobbled_deepslate", 3}, {"tuff", 2}, {"smooth_basalt", 2}, {"andesite", 1}}); break;
        case Rock::ironstone:
            for (const std::string_view name : {"packed_mud", "packed_mud", "dripstone_block", "packed_mud", "dripstone_block", "brown_terracotta"}) {
                streaks_.push_back(world.id(name));
            }
            break;
        case Rock::trachyte: solid_ = world.mix({{"stone", 4}, {"andesite", 3}, {"tuff", 1}, {"cobblestone", 1}}); break;
        case Rock::shale: solid_ = world.mix({{"stone", 3}, {"andesite", 2}, {"tuff", 1}, {"packed_mud", 1}}); break;
        case Rock::sandstone:
            for (const std::string_view name : {"smooth_sandstone", "andesite", "sandstone", "stone", "andesite", "dripstone_block", "stone", "sandstone", "andesite"}) {
                layers_.push_back(world.id(name));
            }
            break;
        case Rock::limestone:
            for (const std::string_view name : {"smooth_sandstone", "sandstone", "sandstone", "smooth_sandstone", "sandstone", "cut_sandstone", "smooth_sandstone", "white_terracotta", "sandstone", "smooth_sandstone", "smooth_sandstone", "sandstone"}) {
                layers_.push_back(world.id(name));
            }
            break;
    }
}

int RockFace::layer(int x, int y, int z) const {
    // The beds lie nearly level and are one to three blocks thick.
    const double bent = y + 3.5 * noise2(0xbed, x / 70.0, z / 70.0) + 0.7 * noise2(0xbee, x / 6.0, z / 6.0);
    return static_cast<int>(std::floor(bent / 1.7));
}

BlockId RockFace::at(int x, int y, int z) const {
    if (!streaks_.empty()) {
        // Massive grey rock that water and lichen have streaked from top to bottom.
        const double stain = 0.8 * noise2(0xb3, (x + 0.7 * z) / 4.0, (y + 0.3 * z) / 13.0) + 0.2 * unit_at(0xb4, x, y, z);
        return streaks_[std::min(streaks_.size() - 1, static_cast<std::size_t>(stain * static_cast<double>(streaks_.size())))];
    }
    if (layers_.empty()) {
        return solid_.at(x, y, z);
    }
    return layers_[static_cast<std::size_t>(hash_at(0xb1, 0, layer(x, y, z), 0) % layers_.size())];
}

bool RockFace::soft(int x, int y, int z) const {
    constexpr double kSoft = 0.3;
    return !layers_.empty() && unit_at(0xb2, 0, layer(x, y, z), 0) < kSoft;
}

}  // namespace real::bush

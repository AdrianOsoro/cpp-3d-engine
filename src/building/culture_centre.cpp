// What stands in the middle of each culture's village.
#include <cmath>
#include <numbers>

#include "building/culture_kit.hpp"

namespace culture {

namespace {

constexpr int R = kCentreReach;

// Coordinates from the middle; h = 0 is the ground's surface block.
struct Stage {
    World& world;
    int x, y, z;
    Dir front;
    void put(int a, int h, int b, std::string_view state) const {
        const Dir right = turn(front, -1), back = opposite(front);
        world.set(x + dx(right) * a + dx(back) * b, y + h, z + dz(right) * a + dz(back) * b, world.id(state));
    }
    void put(int a, int h, int b, const Mix& mix) const {
        const Dir right = turn(front, -1), back = opposite(front);
        const int gx = x + dx(right) * a + dx(back) * b, gz = z + dz(right) * a + dz(back) * b;
        world.set(gx, y + h, gz, mix.at(gx, y + h, gz));
    }
    std::string facing(std::string_view name, Side side, std::string_view rest) const {
        return std::format("{}[facing={},{}]", name, name_of(turn(front, static_cast<int>(side) - 2)), rest);
    }
    template <typename Block>
    void disc(double r, int h, const Block& block) const {
        for (int a = -R; a <= R; ++a) {
            for (int b = -R; b <= R; ++b) {
                if (std::hypot(a, b) <= r) {
                    put(a, h, b, block);
                }
            }
        }
    }
    // Every cell whose distance from the middle rounds to this ring.
    template <typename Make>
    void ring(double r, Make make) const {
        for (int a = -R; a <= R; ++a) {
            for (int b = -R; b <= R; ++b) {
                if (std::abs(std::hypot(a, b) - r) <= 0.5) {
                    make(a, b);
                }
            }
        }
    }
    void pool(double r, int depth) const {
        for (int a = -R; a <= R; ++a) {
            for (int b = -R; b <= R; ++b) {
                if (std::hypot(a, b) <= r) {
                    for (int h = 0; h > -depth; --h) {
                        put(a, h, b, "water[level=0]");
                    }
                    put(a, -depth, b, "clay");
                }
            }
        }
    }
};

Side outwards(int a, int b) { return std::abs(a) > std::abs(b) ? (a > 0 ? Side::right : Side::left) : (b > 0 ? Side::back : Side::front); }

}  // namespace

void build_centre(World& world, int x, int y, int z, Dir front, Culture culture, std::uint64_t seed) {
    const Stage s{world, x, y, z, front};
    Rng rng(stream_seed(seed, "centre piece"));
    s.disc(R + 0.4, 0, manners_of(world, culture).path);
    switch (culture) {
        case Culture::log: {
            // A midsummer pole hung with wreaths, fires at its foot, and a ring of benches of split logs.
            s.disc(2.3, 0, world.mix({{"cobblestone", 2}, {"stone", 1}}));
            for (int h = 1; h <= 11; ++h) {
                s.put(0, h, 0, h % 4 == 0 ? "spruce_leaves[persistent=true]" : "stripped_birch_log[axis=y]");
            }
            for (int a = -3; a <= 3; ++a) {
                s.put(a, 9, 0, a == 0 ? "stripped_birch_log[axis=y]" : "spruce_fence");
            }
            for (const int side : {-1, 1}) {
                // A wreath under each arm.
                for (int a = -1; a <= 1; ++a) {
                    for (int h = -1; h <= 1; ++h) {
                        if (a != 0 || h != 0) {
                            s.put(3 * side + a, 7 + h, 0, (a + h) % 2 == 0 ? "spruce_leaves[persistent=true]" : rng.chance(0.5) ? "red_wool" : "flowering_azalea_leaves[persistent=true]");
                        }
                    }
                }
            }
            s.put(0, 12, 0, "spruce_slab[type=bottom]");
            for (const auto& [a, b] : {std::pair{0, 2}, std::pair{0, -2}, std::pair{2, 0}, std::pair{-2, 0}}) {
                s.put(a, 1, b, "campfire[facing=north,lit=true,signal_fire=false,waterlogged=false]");
            }
            s.ring(4.5, [&](int a, int b) {
                if (std::abs(a) != std::abs(b) && std::min(std::abs(a), std::abs(b)) != 0 && std::hypot(a, b) < 4.6) {
                    s.put(a, 1, b, s.facing("spruce_stairs", outwards(a, b), "half=bottom"));
                }
            });
            break;
        }
        case Culture::coast: {
            // A round white windmill with cloth sails.
            const Mix white = world.mix({{"white_concrete", 5}, {"calcite", 1}});
            for (int h = 1; h <= 10; ++h) {
                const double r = h < 7 ? 3.4 : 2.9;
                for (int a = -R; a <= R; ++a) {
                    for (int b = -R; b <= R; ++b) {
                        const double d = std::hypot(a, b);
                        if (d <= r) {
                            const bool window = (h == 5 || h == 8) && (a == 0 || b == 0) && d > r - 1;
                            s.put(a, h, b, d <= r - 1 ? Mix(world.id(h == 6 || h == 10 ? "warped_planks" : "air")) : window ? Mix(world.id("light_blue_stained_glass")) : white);
                        }
                    }
                }
            }
            for (int k = 0; k <= 4; ++k) {
                s.disc(3.6 - k * 0.85, 11 + k, k % 2 == 0 ? "blue_concrete" : "light_blue_concrete");
            }
            s.put(0, 1, -3, s.facing("warped_door", Side::back, "half=lower,hinge=left,open=false,powered=false"));
            s.put(0, 2, -3, s.facing("warped_door", Side::back, "half=upper,hinge=left,open=false,powered=false"));
            for (int h = 1; h <= 9; ++h) {
                s.put(0, h, 2, h == 6 || h < 10 ? s.facing("ladder", Side::front, "waterlogged=false") : "air");
            }
            s.put(1, 5, 0, "lantern[hanging=true]");
            s.put(1, 9, 0, "lantern[hanging=true]");
            s.put(0, 9, -3, "stripped_oak_log[axis=y]");
            s.put(0, 9, -4, "stripped_oak_log[axis=y]");
            for (int k = 1; k <= 5; ++k) {
                for (const auto& [a, h] : {std::pair{k, 0}, std::pair{-k, 0}, std::pair{0, k}, std::pair{0, -k}}) {
                    s.put(a, 9 + h, -4, "warped_fence");
                    if (k > 1) {
                        const int side_a = h == 0 ? 0 : h > 0 ? 1 : -1, side_h = h == 0 ? (a > 0 ? -1 : 1) : 0;
                        s.put(a + side_a, 9 + h + side_h, -4, "white_wool");
                    }
                }
            }
            break;
        }
        case Culture::desert: {
            // A domed well between four palms' worth of shade.
            s.pool(1.6, 3);
            s.ring(2.4, [&](int a, int b) { s.put(a, 1, b, (a == 0 || b == 0) ? "cut_sandstone_slab[type=bottom]" : "cut_sandstone"); });
            for (const int a : {-3, 3}) {
                for (const int b : {-3, 3}) {
                    for (int h = 1; h <= 4; ++h) {
                        s.put(a, h, b, h == 1 || h == 4 ? "chiseled_sandstone" : "cut_sandstone");
                    }
                }
            }
            for (int k = 0; k <= 4; ++k) {
                s.disc(std::sqrt(std::max(0.0, 20.5 - k * k * 1.15)), 5 + k, k == 0 ? "smooth_sandstone" : "cyan_terracotta");
            }
            s.disc(2.6, 5, "air");
            s.disc(1.9, 6, "air");
            s.put(0, 10, 0, "sandstone_wall");
            s.put(0, 8, 0, "iron_chain[axis=y]");
            s.put(0, 7, 0, "iron_chain[axis=y]");
            s.put(0, 6, 0, "lantern[hanging=true]");
            for (const int a : {-4, 4}) {
                s.put(a, 1, 0, s.facing("smooth_sandstone_stairs", a > 0 ? Side::right : Side::left, "half=bottom"));
            }
            break;
        }
        case Culture::canal: {
            // A basin of water crossed by a white drawbridge.
            for (int a = -R; a <= R; ++a) {
                for (int b = -2; b <= 2; ++b) {
                    const bool rim = std::abs(b) == 2 || std::abs(a) == R;
                    s.put(a, 0, b, rim ? "stone_bricks" : "water[level=0]");
                    s.put(a, -1, b, rim ? "stone_bricks" : "water[level=0]");
                    s.put(a, -2, b, "stone_bricks");
                }
            }
            for (int b = -2; b <= 2; ++b) {
                for (int a = -1; a <= 1; ++a) {
                    s.put(a, 1, b, std::abs(b) == 2 ? s.facing("dark_oak_stairs", b > 0 ? Side::front : Side::back, "half=bottom") : "dark_oak_slab[type=double]");
                }
                for (const int a : {-2, 2}) {
                    s.put(a, 1, b, std::abs(b) == 2 ? "white_concrete" : "smooth_quartz_slab[type=top]");
                    s.put(a, 2, b, "birch_fence");
                }
            }
            for (const int a : {-2, 2}) {
                for (int h = 2; h <= 6; ++h) {
                    s.put(a, h, 2, "white_concrete");
                }
                for (int b = -2; b <= 4; ++b) {
                    s.put(a, 7, b, "smooth_quartz_slab[type=bottom]");
                }
                for (int h = 3; h <= 6; ++h) {
                    s.put(a, h, -2, "iron_chain[axis=y]");
                }
            }
            for (int a = -1; a <= 1; ++a) {
                s.put(a, 7, 2, "white_concrete");
                s.put(a, 7, 4, "polished_deepslate");
            }
            s.put(0, 6, 2, "lantern[hanging=true]");
            for (const int a : {-4, 4}) {
                s.put(a, 1, 2, "potted_red_tulip");
                s.put(a, 1, 3, "stone_brick_wall");
                s.put(a, 2, 3, "lantern[hanging=false]");
            }
            break;
        }
        case Culture::slate: {
            // A stepped market cross with a trough at its foot.
            const Mix stone = world.mix({{"stone_bricks", 3}, {"andesite", 1}, {"mossy_stone_bricks", 1}});
            for (int k = 0; k < 3; ++k) {
                for (int a = -3 + k; a <= 3 - k; ++a) {
                    for (int b = -3 + k; b <= 3 - k; ++b) {
                        const bool rim = std::abs(a) == 3 - k || std::abs(b) == 3 - k;
                        const Side in = across(outwards(a, b));
                        s.put(a, 1 + k, b, rim ? Mix(world.id(s.facing("stone_brick_stairs", in, "half=bottom"))) : stone);
                    }
                }
            }
            for (int h = 3; h <= 8; ++h) {
                s.put(0, h, 0, h == 3 ? "chiseled_stone_bricks" : "polished_andesite");
            }
            for (const Side side : all_sides) {
                s.put(du(side), 8, dv(side), s.facing("stone_brick_stairs", across(side), "half=top"));
                s.put(du(side), 9, dv(side), "lantern[hanging=false]");
            }
            s.put(0, 9, 0, "chiseled_stone_bricks");
            s.put(0, 10, 0, "stone_brick_wall");
            for (int a = -1; a <= 1; ++a) {
                s.put(a, 1, -5, "water_cauldron[level=3]");
            }
            break;
        }
        case Culture::stilt: {
            // An open pavilion over a lily pond.
            s.pool(4.3, 2);
            for (int a = -2; a <= 2; ++a) {
                for (int b = -2; b <= 2; ++b) {
                    const bool post = std::abs(a) == 2 && std::abs(b) == 2;
                    s.put(a, 1, b, "bamboo_mosaic");
                    if (post) {
                        for (int h = -1; h <= 4; ++h) {
                            s.put(a, h, b, "jungle_log[axis=y]");
                        }
                    } else if ((std::abs(a) == 2 && b != 0) || (std::abs(b) == 2 && b > 0)) {
                        s.put(a, 2, b, "bamboo_fence");
                    }
                }
            }
            for (int k = 0; k <= 3; ++k) {
                for (int a = -3 + k; a <= 3 - k; ++a) {
                    for (int b = -3 + k; b <= 3 - k; ++b) {
                        const bool rim = std::abs(a) == 3 - k || std::abs(b) == 3 - k;
                        s.put(a, 5 + k, b, rim ? (k == 3 ? "bamboo_mosaic" : s.facing("bamboo_mosaic_stairs", across(outwards(a, b)), "half=bottom")) : k == 0 ? "jungle_planks" : "bamboo_mosaic");
                    }
                }
            }
            s.put(0, 9, 0, "bamboo_fence");
            s.put(0, 4, 0, "lantern[hanging=true]");
            for (int b = -5; b <= -3; ++b) {
                s.put(0, 1, b, b == -5 ? s.facing("jungle_stairs", Side::back, "half=bottom") : "jungle_planks");
                for (const int a : {-1, 1}) {
                    s.put(a, 1, b, b == -5 ? s.facing("jungle_stairs", Side::back, "half=bottom") : "jungle_planks");
                }
            }
            for (const auto& [a, b] : {std::pair{4, 0}, std::pair{-3, 2}, std::pair{1, 4}, std::pair{-4, -1}, std::pair{3, -2}}) {
                s.put(a, 1, b, "lily_pad");
            }
            break;
        }
        case Culture::garden: {
            // An arched bridge over a pond, under a red tree.
            s.pool(3.8, 2);
            static constexpr std::array<int, 11> kArch{0, 1, 2, 3, 4, 4, 4, 3, 2, 1, 0};  // in half blocks
            for (int a = -4; a <= 4; ++a) {
                const int t = kArch[static_cast<std::size_t>(a + 5)];
                for (int b = -1; b <= 1; ++b) {
                    s.put(a, (t + 1) / 2, b, t % 2 != 0 ? "mangrove_slab[type=bottom]" : "mangrove_planks");
                }
                for (const int b : {-2, 2}) {
                    if (std::abs(a) <= 3) {
                        s.put(a, (t + 1) / 2, b, "mangrove_planks");
                        s.put(a, (t + 1) / 2 + 1, b, "mangrove_fence");
                    }
                }
            }
            for (int h = 1; h <= 5; ++h) {
                s.put(0, h, 4, "dark_oak_log[axis=y]");
            }
            s.put(0, 0, 4, "grass_block[snowy=false]");
            for (int a = -3; a <= 3; ++a) {
                for (int h = 4; h <= 8; ++h) {
                    for (int b = 2; b <= 5; ++b) {
                        if (std::hypot(a, (h - 6) * 1.3, b - 4) < 2.9 && !(a == 0 && b == 4 && h <= 5)) {
                            s.put(a, h, b, "red_poplar_leaves[persistent=true]");
                        }
                    }
                }
            }
            for (const int a : {-4, 4}) {
                s.put(a, 1, -3, "andesite_wall");
                s.put(a, 2, -3, "polished_andesite");
                s.put(a, 3, -3, "lantern[hanging=false]");
                s.put(a, 4, -3, "stone_brick_slab[type=bottom]");
            }
            s.put(-2, 1, -2, "lily_pad");
            s.put(2, 1, 3, "lily_pad");
            break;
        }
        case Culture::hillside: {
            // A tiled fountain in three bright basins.
            static constexpr std::array kTiles{"yellow_glazed_terracotta[facing=north]", "light_blue_glazed_terracotta[facing=north]", "orange_glazed_terracotta[facing=north]"};
            for (int k = 0; k < 3; ++k) {
                const double r = 4.4 - k * 1.5;
                for (int h = 1; h <= 1 + k; ++h) {
                    s.disc(r, h, h == 1 + k ? "water[level=0]" : "terracotta");
                }
                for (int a = -R; a <= R; ++a) {
                    for (int b = -R; b <= R; ++b) {
                        const double d = std::hypot(a, b);
                        if (d <= r && d > r - 1.05) {
                            s.put(a, 1 + k, b, kTiles[static_cast<std::size_t>(k)]);
                        }
                    }
                }
            }
            s.put(0, 3, 0, "smooth_quartz");
            s.put(0, 4, 0, "quartz_pillar[axis=y]");
            s.put(0, 5, 0, "quartz_pillar[axis=y]");
            s.put(0, 6, 0, "chiseled_quartz_block");
            s.put(0, 7, 0, "lantern[hanging=false]");
            for (const auto& [a, b] : {std::pair{4, 0}, std::pair{-4, 0}, std::pair{0, 4}, std::pair{0, -4}}) {
                s.put(a, 2, b, "potted_pink_tulip");
            }
            break;
        }
        case Culture::prairie: {
            // A wind pump over a stock tank.
            for (int h = 1; h <= 10; ++h) {
                const int r = h <= 3 ? 2 : h <= 7 ? 1 : 0;
                for (const int a : {-r, r}) {
                    for (const int b : {-r, r}) {
                        s.put(a, h, b, "oak_fence");
                    }
                }
                if (h == 3 || h == 7) {
                    for (int a = -r; a <= r; ++a) {
                        for (int b = -r; b <= r; ++b) {
                            if (std::max(std::abs(a), std::abs(b)) == r) {
                                s.put(a, h, b, "oak_planks");
                            }
                        }
                    }
                    s.put(0, h, 0, "oak_planks");
                    if (h == 3) {
                        s.put(1, h, 0, "oak_planks");
                        s.put(-1, h, 0, "oak_planks");
                    }
                }
            }
            for (int h = 1; h <= 6; ++h) {
                s.put(0, h, 0, h == 3 ? "oak_planks" : "iron_bars");
            }
            s.put(0, 8, 0, "oak_planks");
            s.put(0, 9, 0, "oak_planks");
            s.put(0, 11, 0, "iron_block");
            s.put(0, 11, -1, "polished_deepslate");
            for (int a = -2; a <= 2; ++a) {
                for (int h = -2; h <= 2; ++h) {
                    const double d = std::hypot(a, h);
                    if (d > 0.5 && d < 2.6 && (a == 0 || h == 0 || std::abs(a) == std::abs(h))) {
                        s.put(a, 11 + h, -1, "white_concrete");
                    } else if (d >= 0.5 && d < 2.6) {
                        s.put(a, 11 + h, -1, "light_gray_stained_glass");
                    }
                }
            }
            s.put(0, 11, 1, "oak_fence");
            s.put(0, 11, 2, "red_concrete");
            s.put(0, 12, 2, "red_concrete");
            for (int a = -3; a <= 3; ++a) {
                for (int b = 3; b <= 5; ++b) {
                    const bool rim = std::abs(a) == 3 || b == 3 || b == 5;
                    s.put(a, 1, b, rim ? "spruce_planks" : "water[level=0]");
                }
            }
            s.put(4, 1, -3, "hay_block[axis=x]");
            s.put(-4, 1, -2, "oak_fence");
            s.put(-4, 2, -2, "lantern[hanging=false]");
            break;
        }
        case Culture::eco: {
            // A living tree through a round glass roof that shades a ring of seats and gathers rain.
            s.disc(1.2, 0, "grass_block[snowy=false]");
            for (int k = 0; k < 8; ++k) {
                const double angle = (k + 0.5) * std::numbers::pi / 4;
                const int a = static_cast<int>(std::lround(std::cos(angle) * 4.2)), b = static_cast<int>(std::lround(std::sin(angle) * 4.2));
                for (int h = 1; h <= 3; ++h) {
                    s.put(a, h, b, "stripped_oak_log[axis=y]");
                }
            }
            for (int a = -R; a <= R; ++a) {
                for (int b = -R; b <= R; ++b) {
                    const double d = std::hypot(a, b);
                    if (d <= 5.3 && d > 1.6) {
                        s.put(a, 4, b, d > 4.4 ? "birch_planks" : (a + b) % 3 == 0 ? "blue_concrete" : "glass");
                    }
                }
            }
            for (int h = 1; h <= 7; ++h) {
                s.put(0, h, 0, "oak_log[axis=y]");
            }
            for (int a = -4; a <= 4; ++a) {
                for (int b = -4; b <= 4; ++b) {
                    for (int h = 6; h <= 10; ++h) {
                        if (std::hypot(a, (h - 8) * 1.4, b) < 3.5 && !(a == 0 && b == 0 && h <= 7)) {
                            s.put(a, h, b, unit_at(seed, a, h, b) < 0.2 ? "flowering_azalea_leaves[persistent=true]" : "oak_leaves[persistent=true]");
                        }
                    }
                }
            }
            s.ring(2.5, [&](int a, int b) {
                if (a != 0 && b != 0 && std::abs(a) != std::abs(b)) {
                    s.put(a, 1, b, s.facing("birch_stairs", across(outwards(a, b)), "half=bottom"));
                }
            });
            for (const auto& [a, b] : {std::pair{3, 0}, std::pair{-3, 0}, std::pair{0, 3}, std::pair{0, -3}}) {
                s.put(a, 3, b, "lantern[hanging=true]");
            }
            break;
        }
        case Culture::timber: break;
    }
}

}  // namespace culture

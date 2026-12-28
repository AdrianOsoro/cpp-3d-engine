#include "detail/streets.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>
#include <string>
#include <vector>

#include "words/labels.hpp"

namespace {

// Room to put something: level ground, nothing on it yet.
bool is_free(const World& world, const CityPlan& plan, int x, int z, int y, int height) {
    if (!Map<int>::inside(x, z) || plan.ground(x, z) != y) {
        return false;
    }
    for (int h = 1; h <= height; ++h) {
        if (world.get(x, y + h, z) != air) {
            return false;
        }
    }
    return true;
}

void lamp(World& world, int x, int y, int z, Dir over, bool grand) {
    if (grand) {
        world.set(x, y + 1, z, world.id("chiseled_stone_bricks"));
        world.set(x, y + 2, z, world.id("stone_brick_wall"));
        world.set(x, y + 3, z, world.id("dark_oak_fence"));
        world.set(x, y + 4, z, world.id("dark_oak_fence"));
        world.set(x, y + 5, z, world.id("dark_oak_fence"));
        world.set_if_air(x + dx(over), y + 5, z + dz(over), world.id("dark_oak_fence"));
        world.set_if_air(x + dx(over), y + 4, z + dz(over), world.id("lantern[hanging=true]"));
    } else {
        world.set(x, y + 1, z, world.id("cobblestone_wall"));
        world.set(x, y + 2, z, world.id("spruce_fence"));
        world.set(x, y + 3, z, world.id("spruce_fence"));
        world.set(x, y + 4, z, world.id("lantern[hanging=false]"));
    }
}

void well(World& world, int x, int y, int z) {
    const BlockId stone = world.id("mossy_cobblestone");
    for (int a = -1; a <= 1; ++a) {
        for (int b = -1; b <= 1; ++b) {
            const bool middle = a == 0 && b == 0;
            for (int h = -4; h <= 1; ++h) {
                world.set(x + a, y + h, z + b, middle ? (h < 0 ? world.id("water[level=0]") : air) : h == 1 ? world.id("cobblestone_wall") : stone);
            }
            if (a != 0 && b != 0) {
                world.set(x + a, y + 2, z + b, world.id("spruce_fence"));
                world.set(x + a, y + 3, z + b, world.id("spruce_fence"));
            }
            world.set(x + a, y + 4, z + b, middle ? world.id("spruce_planks") : b == 0 ? world.id(a < 0 ? "spruce_stairs[facing=east,half=bottom]" : "spruce_stairs[facing=west,half=bottom]")
                                                                                       : world.id(b < 0 ? "spruce_stairs[facing=south,half=bottom]" : "spruce_stairs[facing=north,half=bottom]"));
        }
    }
    world.set(x, y + 5, z, world.id("spruce_slab[type=bottom]"));
    world.set(x, y + 3, z, world.id("iron_chain[axis=y]"));
    world.set(x, y + 2, z, world.id("iron_chain[axis=y]"));
}

void cart(World& world, int x, int y, int z, bool along_x, Rng& rng) {
    static constexpr std::array loads{"hay_block", "barrel[facing=up]", "composter[level=0]", "pumpkin", "white_wool", "melon"};
    const auto put = [&](int a, int h, int b, std::string_view what) { world.set(along_x ? x + a : x + b, y + h, along_x ? z + b : z + a, world.id(what)); };
    for (int a = 0; a < 3; ++a) {
        put(a, 1, 0, "spruce_slab[type=top]");
        put(a, 2, 0, rng.of(loads));
        for (const int b : {-1, 1}) {
            if (a != 1) {
                put(a, 1, b, std::format("dark_oak_trapdoor[facing={},half=bottom,open=true]", along_x ? (b < 0 ? "north" : "south") : (b < 0 ? "west" : "east")));
            }
        }
    }
    put(3, 1, 0, "spruce_fence");
}

}  // namespace

void dress_streets(World& world, const CityPlan& plan, std::uint64_t seed) {
    Rng rng(stream_seed(seed, "streets-detail"));
    int count = 0;
    for (const Road& road : plan.roads) {
        const bool grand = road.use == Use::main_road;
        const int spacing = grand ? 22 : 34;
        int side = 1;
        for (std::size_t i = 10; i + 10 < road.samples.size(); i += static_cast<std::size_t>(spacing)) {
            side = -side;
            const RoadSample& s = road.samples[i];
            const Dir over = std::abs(s.along_z) > std::abs(s.along_x) ? (side * -s.along_z > 0 ? Dir::west : Dir::east) : (side * s.along_x > 0 ? Dir::north : Dir::south);
            // Wide roads have room for lamps on the kerb; elsewhere they stand just off the road.
            for (const double out : grand ? std::array{road.width / 2.0 - 0.6, road.width / 2.0 + 0.7} : std::array{road.width / 2.0 + 0.6, road.width / 2.0 + 1.5}) {
                const int x = static_cast<int>(s.x - s.along_z * side * out);
                const int z = static_cast<int>(s.z + s.along_x * side * out);
                if (!Map<int>::inside(x, z) || !is_free(world, plan, x, z, plan.ground(x, z), 5) || plan.use(x, z) == Use::apron ||
                    plan.use(x, z) == Use::river || plan.use(x, z) == Use::sea || plan.use(x, z) == Use::lot || plan.use(x, z) == Use::landmark) {
                    continue;
                }
                lamp(world, x, plan.ground(x, z), z, over, grand);
                break;
            }
            // Something beside the road, now and then.
            const RoadSample& t = road.samples[i + 7];
            const double out = road.width / 2.0 + 2.6;
            const int x = static_cast<int>(t.x + t.along_z * side * out);
            const int z = static_cast<int>(t.z - t.along_x * side * out);
            if (!Map<int>::inside(x, z)) {
                continue;
            }
            const int y = plan.ground(x, z);
            bool room = true;
            for (int a = -1; a <= 3; ++a) {
                for (int b = -1; b <= 1; ++b) {
                    room &= Map<int>::inside(x + a, z + b) && plan.use(x + a, z + b) == Use::open && std::abs(plan.ground(x + a, z + b) - y) <= 1 &&
                            world.get(x + a, y + 2, z + b) == air && plan.wall_distance(x + a, z + b) > 5;
                }
            }
            if (!room) {
                continue;
            }
            for (int a = -1; a <= 3; ++a) {
                for (int b = -1; b <= 1; ++b) {
                    world.set(x + a, y, z + b, world.id((a + b) % 2 == 0 ? "coarse_dirt" : "gravel"));
                    world.set(x + a, y + 1, z + b, air);
                }
            }
            switch (count++ % 4) {
                case 0: well(world, x + 1, y, z); break;
                case 1: cart(world, x, y, z, true, rng); break;
                case 2:  // a bench under a hedge
                    for (int a = 0; a <= 2; ++a) {
                        world.set(x + a, y + 1, z, world.id("spruce_stairs[facing=north,half=bottom]"));
                        world.set(x + a, y + 1, z - 1, world.id("oak_leaves[persistent=true]"));
                    }
                    break;
                default:  // a pile of crates
                    for (int a = 0; a <= 2; ++a) {
                        world.set(x + a, y + 1, z, world.id("barrel[facing=up]"));
                        if (a < 2) {
                            world.set(x + a, y + 1, z - 1, world.id(a == 0 ? "hay_block[axis=x]" : "barrel[facing=east]"));
                        }
                    }
                    world.set(x + 1, y + 2, z, world.id("barrel[facing=south]"));
            }
        }
    }
}

void build_market(World& world, const CityPlan& plan, std::uint64_t seed) {
    Rng rng(stream_seed(seed, "market"));
    const int cx = static_cast<int>(plan.market.x);
    const int cz = static_cast<int>(plan.market.z);
    const int y = plan.ground(cx, cz);

    // The fountain: three basins, each spilling into the one below.
    const Mix stone = world.mix({{"polished_diorite", 3}, {"smooth_stone", 2}, {"stone_bricks", 1}});
    const BlockId water = world.id("water[level=0]");
    for (int z = -8; z <= 8; ++z) {
        for (int x = -8; x <= 8; ++x) {
            const double d = std::hypot(x, z);
            if (d < 7.4) {
                world.set(cx + x, y, cz + z, stone.at(x, y, z));
                world.set(cx + x, y + 1, cz + z, d > 6.3 ? stone.at(x, y + 1, z) : d > 1.6 ? water : stone.at(x, y + 1, z));
            } else if (d < 8.4) {
                const Dir in = std::abs(x) > std::abs(z) ? (x < 0 ? Dir::east : Dir::west) : (z < 0 ? Dir::south : Dir::north);
                world.set(cx + x, y + 1, cz + z, world.id(std::format("stone_brick_stairs[facing={},half=bottom]", name_of(in))));
            }
            if (d < 1.6) {
                for (int h = 2; h <= 4; ++h) {
                    world.set(cx + x, y + h, cz + z, world.id("quartz_pillar[axis=y]"));
                }
            }
            if (d < 3.4) {
                world.set(cx + x, y + 5, cz + z, stone.at(x, y + 5, z));
                world.set(cx + x, y + 6, cz + z, d > 2.4 ? world.id("smooth_quartz_slab[type=bottom]") : water);
            }
        }
    }
    for (int h = 6; h <= 9; ++h) {
        world.set(cx, y + h, cz, world.id(h == 9 ? "sea_lantern" : "quartz_pillar[axis=y]"));
    }
    world.set(cx, y + 10, cz, water);
    for (const Dir d : all_dirs) {
        // Falling water on each face of the column and over the upper basin.
        for (int h = 7; h <= 10; ++h) {
            world.set(cx + dx(d), y + h, cz + dz(d), world.id(h == 10 ? "water[level=1]" : "water[level=8]"));
        }
        for (int h = 2; h <= 6; ++h) {
            world.set(cx + dx(d) * 4, y + h, cz + dz(d) * 4, world.id(h == 6 ? "water[level=1]" : "water[level=8]"));
        }
        world.set(cx + dx(d) * 3, y + 6, cz + dz(d) * 3, water);
    }

    static constexpr std::array colours{"red", "yellow", "blue", "lime", "orange", "cyan", "magenta", "green", "white", "purple", "light_blue", "pink"};
    static constexpr std::array goods{"pumpkin", "melon", "hay_block", "barrel[facing=up]", "composter[level=8]", "decorated_pot", "cake", "bookshelf",
                                      "honeycomb_block", "loom", "potted_red_tulip", "potted_cornflower", "cauldron", "white_wool", "red_wool",
                                      "blue_carpet", "lantern[hanging=false]", "gold_block", "amethyst_block", "fletching_table", "anvil", "potted_fern", "dried_kelp_block", "packed_ice"};
    int stalls = 0;
    const auto stall = [&](int sx, int sz, bool along_x) {
        const int w = along_x ? 5 : 3, d = along_x ? 3 : 5;
        for (int a = -1; a <= w; ++a) {
            for (int b = -1; b <= d; ++b) {
                const int x = sx + a, z = sz + b;
                if (!Map<int>::inside(x, z) || plan.use(x, z) != Use::plaza || plan.ground(x, z) != y || world.get(x, y + 1, z) != air || world.get(x, y + 4, z) != air) {
                    return;
                }
            }
        }
        const std::string colour = colours[static_cast<std::size_t>(stalls) % colours.size()];
        for (int a = 0; a < w; ++a) {
            for (int b = 0; b < d; ++b) {
                const bool corner = (a == 0 || a == w - 1) && (b == 0 || b == d - 1);
                const int along = along_x ? a : b, across = along_x ? b : a;
                const int x = sx + a, z = sz + b;
                if (corner) {
                    world.set(x, y + 1, z, world.id("spruce_fence"));
                    world.set(x, y + 2, z, world.id("spruce_fence"));
                } else if (across == 0) {
                    world.set(x, y + 1, z, world.id(along % 2 == 0 ? "spruce_slab[type=top]" : "barrel[facing=up]"));
                    world.set(x, y + 2, z, world.id(goods[(static_cast<std::size_t>(stalls) * 3 + static_cast<std::size_t>(along)) % goods.size()]));
                } else if (across == 2 && along == 2) {
                    world.set(x, y + 1, z, world.id("chest[facing=north]"));
                }
                // A striped awning, higher in the middle.
                const std::string cloth = along % 2 == 0 ? colour : std::string("white");
                if (across == 1) {
                    world.set(x, y + 4, z, world.id(cloth + "_carpet"));
                    world.set(x, y + 3, z, world.id(cloth + "_wool"));
                } else {
                    world.set(x, y + 3, z, world.id(cloth + "_wool"));
                }
            }
        }
        world.set(sx + (along_x ? 2 : 1), y + 2, sz + (along_x ? 1 : 2), world.id("lantern[hanging=true]"));
        label_stall(world, along_x ? sx + 1 : sx - 1, y + 1, along_x ? sz - 1 : sz + 1, along_x ? Dir::north : Dir::west, names::at(seed, sx, y, sz));
        ++stalls;
    };
    for (const auto& [radius_x, radius_z, turn] : {std::array{20.5, 17.5, 0.12}, std::array{13.0, 12.0, 0.3}, std::array{25.5, 22.0, 0.2}}) {
        for (double angle = turn; angle < 2 * std::numbers::pi + turn; angle += 0.09) {
            const double c = std::cos(angle), s = std::sin(angle);
            stall(cx + static_cast<int>(c * radius_x) - 2, cz + static_cast<int>(s * radius_z) - 1, std::abs(s) > std::abs(c));
        }
    }
    (void)rng;
}

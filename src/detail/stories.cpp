#include "detail/stories.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include "core/noise.hpp"
#include "detail/nature.hpp"
#include "landmarks/shapes.hpp"

namespace {

class Stories {
public:
    Stories(World& world, CityPlan& plan, std::uint64_t seed) : w_(world), plan_(plan), seed_(stream_seed(seed, "stories")), rng_(seed_) {}

    void tell() {
        washing();
        shrine();
        wedding_table();
        children_swing();
        crashed_cart();
        hunters_camp();
        lone_grave();
        woodcutter();
        sword_in_stone();
        hermit();
        wreck();
        watch_fire();
        chess_players();
    }

private:
    struct Place {
        int x = -1, y = 0, z = 0;
        explicit operator bool() const { return x >= 0; }
    };

    // Everything is placed by its distance from the middle of a cleared, level patch.
    void put(const Place& p, int a, int h, int b, std::string_view what) { w_.set(p.x + a, p.y + h, p.z + b, w_.id(what)); }

    // The best open patch reaching `reach` blocks each way: nearly level, free of buildings, with every cell passing `want`.
    template <typename Want>
    Place find(int reach, int slope, std::uint64_t salt, Want want) {
        Place best;
        std::uint64_t lowest = ~std::uint64_t{0};
        for (int z = 12; z < region_size - 12; ++z) {
            for (int x = 12; x < region_size - 12; ++x) {
                const std::uint64_t lot = hash_at(seed_ ^ salt, x, 0, z);
                if (lot >= lowest || plan_.use(x, z) != Use::open || !want(x, z)) {
                    continue;
                }
                const int y = plan_.ground(x, z);
                bool good = true;
                for (int b = -reach; b <= reach && good; ++b) {
                    for (int a = -reach; a <= reach && good; ++a) {
                        good = plan_.use(x + a, z + b) == Use::open && std::abs(plan_.ground(x + a, z + b) - y) <= slope && w_.get(x + a, y + slope + 2, z + b) == air &&
                               w_.get(x + a, plan_.ground(x + a, z + b) + 1, z + b) == air;
                    }
                }
                if (good) {
                    lowest = lot;
                    best = {x, y, z};
                }
            }
        }
        if (best) {
            for (int b = -reach; b <= reach; ++b) {
                for (int a = -reach; a <= reach; ++a) {
                    const int x = best.x + a, z = best.z + b;
                    for (int y = std::min(plan_.ground(x, z), best.y); y <= best.y; ++y) {
                        w_.set(x, y, z, w_.id(y == best.y ? "grass_block[snowy=false]" : "dirt"));
                    }
                    for (int y = best.y + 1; y <= best.y + slope + 1; ++y) {
                        w_.set(x, y, z, air);
                    }
                    plan_.use(x, z) = Use::apron;  // nothing else is planted here
                    plan_.height(x, z) = static_cast<float>(best.y);
                }
            }
        }
        return best;
    }

    bool town(int x, int z) const {
        int houses = 0;
        for (const Dir d : all_dirs) {
            for (int r = 3; r <= 24; r += 3) {
                const int nx = x + dx(d) * r, nz = z + dz(d) * r;
                if (Map<int>::inside(nx, nz) && plan_.use(nx, nz) == Use::lot) {
                    ++houses;
                    break;
                }
            }
        }
        return houses >= 3 && plan_.wall_distance(x, z) > 6;
    }
    bool country(int x, int z) const { return !town(x, z) && plan_.wall_distance(x, z) > 13; }

    // Lines of clothes from house to house, over the narrowest gaps.
    void washing() {
        static constexpr std::array cloth{"white_wool", "light_blue_wool", "white_wool", "red_wool", "yellow_wool", "white_wool", "green_wool"};
        std::vector<Place> hung;
        for (const Road& road : plan_.roads) {
            if (road.use != Use::alley && road.use != Use::street) {
                continue;
            }
            for (std::size_t i = 10; i + 10 < road.samples.size() && hung.size() < 9; i += 3) {
                const int x = static_cast<int>(road.samples[i].x), z = static_cast<int>(road.samples[i].z);
                const int y = plan_.ground(x, z) + 6;
                if (std::ranges::any_of(hung, [&](const Place& p) { return std::hypot(p.x - x, p.z - z) < 30; })) {
                    continue;
                }
                const Dir way = std::abs(road.samples[i].along_x) > std::abs(road.samples[i].along_z) ? Dir::south : Dir::east;
                const auto wall = [&](int sign) {
                    for (int r = 1; r <= 7; ++r) {
                        const int nx = x + dx(way) * r * sign, nz = z + dz(way) * r * sign;
                        if (!Map<int>::inside(nx, nz) || w_.get(nx, y - 1, nz) != air || w_.get(nx, y, nz) != air) {
                            const std::string_view there = Map<int>::inside(nx, nz) ? w_.state(w_.get(nx, y, nz)) : "";
                            const bool holds = there.contains("planks") || there.contains("_log") || there.contains("terracotta") || there.contains("brick") ||
                                               there.contains("stone") || there.contains("mud") || there.contains("calcite") || there.contains("diorite");
                            return holds && !there.contains("slab") && !there.contains("stairs") && !there.contains("wall") ? r : 0;
                        }
                    }
                    return 0;
                };
                const int one = wall(1), other = wall(-1);
                if (one == 0 || other == 0 || one + other < 4) {
                    continue;
                }
                for (int r = 1 - other; r < one; ++r) {
                    const int nx = x + dx(way) * r, nz = z + dz(way) * r;
                    w_.set(nx, y, nz, w_.id(std::format("iron_chain[axis={}]", dx(way) != 0 ? "x" : "z")));
                    if ((r + 40) % 2 == 0 && r > 1 - other && r < one - 1) {
                        w_.set(nx, y - 1, nz, w_.id(cloth[static_cast<std::size_t>(rng_.pick(0, 6))]));
                    }
                }
                hung.push_back({x, y, z});
            }
        }
    }

    // Tucked in behind the houses, where only those who know it come: an old stone niche from before the cathedral.
    void shrine() {
        const Place p = find(2, 2, 1, [&](int x, int z) { return town(x, z) && z > 250; });
        if (!p) {
            return;
        }
        for (int a = -2; a <= 2; ++a) {
            for (int b = -2; b <= 2; ++b) {
                put(p, a, 0, b, (a + b) % 2 == 0 ? "mossy_cobblestone" : "moss_block");
            }
            put(p, a, 1, -2, "mossy_stone_bricks");
            put(p, a, 2, -2, std::abs(a) == 2 ? "mossy_stone_brick_wall" : "mossy_stone_bricks");
            if (std::abs(a) <= 1) {
                put(p, a, 3, -2, a == 0 ? "chiseled_stone_bricks" : a < 0 ? "mossy_stone_brick_stairs[facing=east,half=bottom]" : "mossy_stone_brick_stairs[facing=west,half=bottom]");
            }
        }
        put(p, 0, 1, -1, "mossy_stone_brick_slab[type=top]");
        put(p, 0, 2, -1, "soul_lantern[hanging=false]");
        put(p, -1, 1, -1, "candle[candles=4,lit=true]");
        put(p, 1, 1, -1, "candle[candles=2,lit=true]");
        put(p, -2, 1, -1, "potted_red_tulip");
        put(p, 2, 1, -1, "potted_wither_rose");
        put(p, -2, 1, 1, "azalea_leaves[persistent=true]");
        put(p, 2, 1, 1, "flowering_azalea_leaves[persistent=true]");
        put(p, 2, 2, 1, "flowering_azalea_leaves[persistent=true]");
        put(p, -2, 1, 0, "azalea_leaves[persistent=true]");
    }

    // The table is still laid; the garlands are up. Two places at its head are empty.
    void wedding_table() {
        const Place p = find(3, 2, 2, [&](int x, int z) { return town(x, z) && x > 170; });
        if (!p) {
            return;
        }
        for (int a = -2; a <= 2; ++a) {
            put(p, a, 1, 0, "birch_slab[type=top]");
            put(p, a, 2, 0, a % 2 == 0 ? "candle[candles=2,lit=true]" : a < 0 ? "cake[bites=2]" : "potted_white_tulip");
            put(p, a, 1, -1, "birch_stairs[facing=north,half=bottom]");
            put(p, a, 1, 1, "birch_stairs[facing=south,half=bottom]");
        }
        for (const int a : {-3, 3}) {
            for (const int b : {-3, 3}) {
                for (int h = 1; h <= 3; ++h) {
                    put(p, a, h, b, "birch_fence");
                }
            }
        }
        for (int a = -3; a <= 3; ++a) {
            for (const int b : {-3, 3}) {
                put(p, a, 4, b, a % 2 == 0 ? "flowering_azalea_leaves[persistent=true]" : "birch_leaves[persistent=true]");
            }
            put(p, a, 4, 0, "iron_chain[axis=x]");
        }
        for (int b = -2; b <= 2; ++b) {
            put(p, -3, 4, b, "birch_leaves[persistent=true]");
            put(p, 3, 4, b, "flowering_azalea_leaves[persistent=true]");
        }
        put(p, -1, 3, 0, "lantern[hanging=true]");
        put(p, 1, 3, 0, "lantern[hanging=true]");
    }

    void children_swing() {
        const Place p = find(2, 2, 3, [&](int x, int z) { return town(x, z) && x < 200; });
        if (!p) {
            return;
        }
        for (const int a : {-2, 2}) {
            for (int h = 1; h <= 4; ++h) {
                put(p, a, h, 0, "spruce_fence");
            }
        }
        for (int a = -2; a <= 2; ++a) {
            put(p, a, 5, 0, "stripped_spruce_log[axis=x]");
        }
        for (const int a : {-1, 1}) {
            put(p, a, 4, 0, "iron_chain[axis=y]");
            put(p, a, 3, 0, "iron_chain[axis=y]");
            put(p, a, 2, 0, "spruce_slab[type=bottom]");
        }
        put(p, 0, 0, 0, "coarse_dirt");
        put(p, 1, 0, 0, "coarse_dirt");
        put(p, -1, 0, 0, "coarse_dirt");
        put(p, 0, 1, 2, "red_wool");  // somebody's ball
        put(p, -2, 1, -2, "jack_o_lantern[facing=south]");
    }

    // A wheel came off outside the gate, and the harvest rolled down the bank.
    void crashed_cart() {
        const Place p = find(3, 3, 4, [&](int x, int z) {
            return country(x, z) && [&] {
                for (const Dir d : all_dirs) {
                    const int nx = x + dx(d) * 6, nz = z + dz(d) * 6;
                    if (Map<int>::inside(nx, nz) && plan_.use(nx, nz) == Use::main_road) {
                        return true;
                    }
                }
                return false;
            }();
        });
        if (!p) {
            return;
        }
        for (int a = -1; a <= 1; ++a) {
            put(p, a, 1, 0, a == 1 ? "spruce_slab[type=bottom]" : "spruce_stairs[facing=west,half=top]");
            put(p, a, 1, 1, a == 1 ? "spruce_slab[type=bottom]" : "spruce_stairs[facing=west,half=top]");
        }
        put(p, -1, 1, -1, "dark_oak_trapdoor[facing=north,half=bottom,open=true]");
        put(p, 2, 1, -2, "dark_oak_trapdoor[facing=north,half=bottom,open=false]");
        put(p, -1, 2, 0, "pumpkin");
        for (const auto& [a, b] : {std::pair{2, 2}, {3, 0}, {0, -3}, {-3, 2}, {3, 3}}) {
            put(p, a, 1, b, (a + b) % 2 == 0 ? "pumpkin" : "melon");
        }
        put(p, -2, 1, -1, "hay_block[axis=x]");
        put(p, 0, 1, 2, "campfire[lit=false,signal_fire=false]");  // they waited for help
    }

    void hunters_camp() {
        const Place p = find(3, 2, 5, [&](int x, int z) { return country(x, z) && z < 170 && plan_.ground(x, z) > 100; });
        if (!p) {
            return;
        }
        // A tent of hides, a fire with a pot, and the day's catch hung up.
        for (int b = -3; b <= 0; ++b) {
            put(p, -2, 1, b, "brown_wool");
            put(p, -1, 2, b, "brown_wool");
            put(p, -2, 2, b, "brown_carpet");
            put(p, 0, 2, b, "brown_wool");
            put(p, 1, 1, b, "brown_wool");
            put(p, 1, 2, b, "brown_carpet");
            put(p, -1, 3, b, "spruce_slab[type=bottom]");
            put(p, 0, 3, b, "spruce_slab[type=bottom]");
        }
        put(p, -1, 1, -3, "red_bed[facing=north,part=head]");
        put(p, -1, 1, -2, "red_bed[facing=north,part=foot]");
        put(p, 0, 1, -3, "chest[facing=south]");
        put(p, 0, 1, 2, "campfire[lit=true,signal_fire=false]");
        put(p, -2, 1, 2, "stripped_spruce_log[axis=z]");
        put(p, 2, 1, 2, "stripped_spruce_log[axis=z]");
        for (int h = 1; h <= 3; ++h) {
            put(p, 3, h, -2, "spruce_fence");
            put(p, 3, h, 1, "spruce_fence");
        }
        for (int b = -2; b <= 1; ++b) {
            put(p, 3, 4, b, "stripped_spruce_log[axis=z]");
        }
        put(p, 3, 3, -1, "brown_wool");
        put(p, 3, 3, 0, "white_wool");
        put(p, 2, 1, -2, "fletching_table");
    }

    // One grave with fresh flowers, looking out over the sea.
    void lone_grave() {
        const Place p = find(2, 2, 6, [&](int x, int z) { return country(x, z) && z > 330 && (x < 50 || x > 462); });
        if (!p) {
            return;
        }
        put(p, 0, 1, -1, "mossy_stone_brick_wall");
        put(p, 0, 2, -1, "chiseled_stone_bricks");
        put(p, 0, 0, 0, "podzol[snowy=false]");
        put(p, 0, 0, 1, "coarse_dirt");
        put(p, 0, 1, 0, "poppy");
        put(p, 1, 1, -1, "lantern[hanging=false]");
        put(p, -1, 1, 0, "potted_blue_orchid");
        put(p, 2, 1, 1, "oak_stairs[facing=east,half=bottom]");  // somebody comes and sits here
        for (int a = -1; a <= 1; ++a) {
            put(p, a, 0, 2, "gravel");
        }
        grow_tree(w_, p.x - 2, p.y + 1, p.z - 2, Tree::cherry, Rng(rng_.bits()));
    }

    void woodcutter() {
        const Place p = find(3, 2, 7, [&](int x, int z) { return country(x, z) && plan_.ground(x, z) > 85 && plan_.ground(x, z) < 150; });
        if (!p) {
            return;
        }
        for (const auto& [a, b] : {std::pair{-3, -2}, {0, -3}, {3, 1}, {-2, 3}, {2, -2}}) {
            put(p, a, 1, b, "spruce_log[axis=y]");  // stumps
        }
        for (int a = -2; a <= 1; ++a) {
            for (int b = 0; b <= 2; ++b) {
                put(p, a, 1, b, "spruce_log[axis=x]");
                if (b != 2) {
                    put(p, a, 2, b, "spruce_log[axis=x]");
                }
            }
        }
        put(p, 3, 1, -1, "stonecutter[facing=west]");
        put(p, 3, 2, 1, "stone_button[face=floor,facing=north,powered=false]");
        put(p, 2, 1, 3, "barrel[facing=up]");
        put(p, 1, 1, -1, "campfire[lit=false,signal_fire=false]");
    }

    void sword_in_stone() {
        const Place p = find(2, 2, 8, [&](int x, int z) { return country(x, z) && z < 120 && plan_.ground(x, z) > 160; });
        if (!p) {
            return;
        }
        for (int a = -2; a <= 2; ++a) {
            for (int b = -2; b <= 2; ++b) {
                if (std::abs(a) + std::abs(b) <= 2) {
                    put(p, a, 0, b, "mossy_cobblestone");
                }
            }
        }
        put(p, 0, 1, 0, "chiseled_stone_bricks");
        for (const Dir d : all_dirs) {
            put(p, dx(d), 1, dz(d), stairs("mossy_stone_brick", opposite(d)));
        }
        put(p, 0, 2, 0, "iron_bars");
        put(p, 0, 3, 0, "waxed_lightning_rod[facing=up]");
        for (const auto& [a, b] : {std::pair{-2, -2}, {2, -2}, {-2, 2}, {2, 2}}) {
            for (int h = 1; h <= 2 + (a + b == 0 ? 1 : 0); ++h) {
                put(p, a, h, b, h == 1 ? "mossy_stone_bricks" : "mossy_stone_brick_wall");  // what is left of a ring of pillars
            }
        }
    }

    // A tiny hut far up the mountain with one bed, one chair and one window towards the city.
    void hermit() {
        const Place p = find(3, 2, 9, [&](int x, int z) { return country(x, z) && z < 90 && plan_.ground(x, z) > 170; });
        if (!p) {
            return;
        }
        for (int a = -2; a <= 2; ++a) {
            for (int b = -2; b <= 2; ++b) {
                const bool wall = std::abs(a) == 2 || std::abs(b) == 2;
                put(p, a, 0, b, wall ? "cobblestone" : "spruce_planks");
                for (int h = 1; h <= 3; ++h) {
                    const bool corner = std::abs(a) == 2 && std::abs(b) == 2;
                    put(p, a, h, b, corner ? "spruce_log[axis=y]" : wall ? (h == 1 ? "mossy_cobblestone" : "spruce_planks") : "air");
                }
                put(p, a, 4, b, std::abs(a) == 0 ? "spruce_planks" : a < 0 ? "spruce_stairs[facing=east,half=bottom]" : "spruce_stairs[facing=west,half=bottom]");
                if (std::abs(a) <= 1) {
                    put(p, a, 4, b, "spruce_planks");
                    put(p, a, 5, b, a == 0 ? "spruce_planks" : a < 0 ? "spruce_stairs[facing=east,half=bottom]" : "spruce_stairs[facing=west,half=bottom]");
                }
            }
        }
        put(p, 0, 1, 2, "spruce_door[facing=north,half=lower,hinge=left,open=false,powered=false]");
        put(p, 0, 2, 2, "spruce_door[facing=north,half=upper,hinge=left,open=false,powered=false]");
        put(p, 1, 2, 2, "glass_pane");
        put(p, -2, 2, 0, "glass_pane");
        put(p, 1, 1, -1, "white_bed[facing=north,part=head]");
        put(p, 1, 1, 0, "white_bed[facing=north,part=foot]");
        put(p, -1, 1, -1, "lectern[facing=south,has_book=false,powered=false]");
        put(p, 0, 1, -1, "bookshelf");
        put(p, 0, 2, -1, "lantern[hanging=false]");
        put(p, -1, 1, 1, "spruce_stairs[facing=west,half=bottom]");
        put(p, 3, 1, 0, "composter[level=6]");
        put(p, 3, 1, 1, "potted_fern");
    }

    // A rowing boat drawn up on the sand, stove in, and a chest half dug out beside it.
    void wreck() {
        for (int x = 40; x > 6; --x) {
            for (int z = 426; z < 470; ++z) {
                const int y = plan_.ground(x, z);
                if (plan_.use(x, z) != Use::open || y < sea_level || y > sea_level + 2 || plan_.wall_distance(x, z) < 12 || !w_.state(w_.get(x, y, z)).contains("sand")) {
                    continue;
                }
                bool level = true;
                for (int a = -3; a <= 3 && level; ++a) {
                    for (int b = -2; b <= 2 && level; ++b) {
                        level = plan_.use(x + a, z + b) == Use::open && std::abs(plan_.ground(x + a, z + b) - y) <= 1 && w_.get(x + a, y + 2, z + b) == air;
                    }
                }
                if (!level) {
                    continue;
                }
                const Place p{x, y, z};
                for (int a = -3; a <= 3; ++a) {
                    for (int b = -2; b <= 2; ++b) {
                        w_.set(x + a, y, z + b, w_.id("sandstone"));
                        w_.set(x + a, y + 1, z + b, air);
                        plan_.use(x + a, z + b) = Use::apron;
                    }
                }
                for (int a = -2; a <= 1; ++a) {
                    put(p, a, 1, -1, "oak_stairs[facing=south,half=top]");
                    if (a != 0) {
                        put(p, a, 1, 1, "oak_stairs[facing=north,half=top]");  // one side has a gap
                    }
                }
                put(p, 2, 1, 0, "oak_stairs[facing=west,half=top]");
                put(p, -3, 1, 0, "oak_stairs[facing=east,half=top]");
                put(p, 3, 0, 1, "chest[facing=west]");
                put(p, 3, 1, 2, "skeleton_skull[rotation=10,powered=false]");
                return;
            }
        }
    }

    // On the highest bare spot, wood is stacked for the fire that warns the city.
    void watch_fire() {
        Place best;
        for (int z = 14; z < 150; ++z) {
            for (int x = 14; x < region_size - 14; ++x) {
                if (plan_.use(x, z) == Use::open && plan_.ground(x, z) > best.y && country(x, z) && plan_.ground(x + 2, z) == plan_.ground(x, z) && plan_.ground(x, z + 2) == plan_.ground(x, z)) {
                    best = {x, plan_.ground(x, z), z};
                }
            }
        }
        for (int h = -2; h <= 5; ++h) {
            for (int a = -1; a <= 1; ++a) {
                for (int b = -1; b <= 1; ++b) {
                    const bool rim = a != 0 || b != 0;
                    put(best, a, h, b, h <= 3 ? "cobblestone" : h == 4 ? (rim ? "cobblestone_wall" : "hay_block[axis=y]") : rim ? "air" : "campfire[lit=true,signal_fire=true]");
                    plan_.use(best.x + a, best.z + b) = Use::apron;
                }
            }
        }
        for (int h = 1; h <= 4; ++h) {
            put(best, 0, h, 2, "ladder[facing=south]");
        }
        put(best, 2, 1, 0, "spruce_log[axis=z]");
        put(best, 2, 1, 1, "spruce_log[axis=z]");
    }

    // Two chairs, a board, and a game nobody has finished.
    void chess_players() {
        const Place p = find(1, 1, 10, [&](int x, int z) { return town(x, z) && z > 330; });
        if (!p) {
            return;
        }
        put(p, 0, 1, 0, "polished_blackstone_wall");
        put(p, 0, 2, 0, "white_carpet");
        put(p, -1, 1, 0, "oak_stairs[facing=west,half=bottom]");
        put(p, 1, 1, 0, "oak_stairs[facing=east,half=bottom]");
        put(p, 1, 1, 1, "potted_dandelion");
        put(p, -1, 1, -1, "lantern[hanging=false]");
    }

    World& w_;
    CityPlan& plan_;
    std::uint64_t seed_;
    Rng rng_;
};

}  // namespace

void tell_stories(World& world, CityPlan& plan, std::uint64_t seed) { Stories(world, plan, seed).tell(); }

void burnt_house(World& world, const Lot& lot, std::uint64_t seed) {
    const std::uint64_t noise = stream_seed(seed, "fire");
    const Mix soot = world.mix({{"cobblestone", 3}, {"blackstone", 3}, {"stone_bricks", 1}, {"cobbled_deepslate", 2}});
    const Mix char_ = world.mix({{"coal_block", 2}, {"dark_oak_log[axis=y]", 3}, {"blackstone", 1}});
    const Mix ash = world.mix({{"gray_concrete", 2}, {"light_gray_wool", 1}, {"coarse_dirt", 3}, {"tuff", 2}});
    const Rect house{lot.x0 + 1, lot.z0 + 1, lot.x1 - 1, lot.z1 - 1};
    for (int z = lot.z0; z <= lot.z1; ++z) {
        for (int x = lot.x0; x <= lot.x1; ++x) {
            for (int h = 1; h <= 14; ++h) {
                world.set(x, lot.y + h, z, air);
            }
            world.set(x, lot.y, z, ash.at(x, lot.y, z));
            if (!house.contains(x, z)) {
                continue;
            }
            const bool wall = x == house.x0 || x == house.x1 || z == house.z0 || z == house.z1;
            const bool post = wall && ((x - house.x0) % 4 == 0 || x == house.x1) && ((z - house.z0) % 4 == 0 || z == house.z1);
            const double left = noise2(noise, x / 4.0, z / 4.0);  // how much of the wall still stands here
            const int stand = post ? 3 + static_cast<int>(7 * left) : wall ? static_cast<int>(6.5 * left) : 0;
            for (int h = 1; h <= stand; ++h) {
                world.set(x, lot.y + h, z, (post ? char_ : h > 3 ? char_ : soot).at(x, lot.y + h, z));
            }
            if (!wall && unit_at(noise, x, 0, z) < 0.14) {
                world.set(x, lot.y + 1, z, world.id(unit_at(noise ^ 1, x, 0, z) < 0.3 ? "campfire[lit=true,signal_fire=false]" : unit_at(noise ^ 1, x, 0, z) < 0.6 ? "coal_block" : "dark_oak_slab[type=bottom]"));
            }
        }
    }
    // The chimney is all that stands whole. In front of it, one thing was saved, and the neighbours' buckets are still out.
    const int cx = (house.x0 + house.x1) / 2, cz = (house.z0 + house.z1) / 2;
    for (int h = 1; h <= 10; ++h) {
        world.set(cx, lot.y + h, cz, world.id(h % 4 == 3 ? "granite" : "bricks"));
        world.set(cx + 1, lot.y + h, cz, world.id("bricks"));
    }
    const Dir out = lot.front;
    const int fx = dx(out) != 0 ? (out == Dir::east ? lot.x1 : lot.x0) : cx, fz = dz(out) != 0 ? (out == Dir::south ? lot.z1 : lot.z0) : cz;
    // A way in through the front wall.
    for (int k = 1; k <= 2; ++k) {
        for (int h = 1; h <= 4; ++h) {
            world.set(fx - dx(out) * k, lot.y + h, fz - dz(out) * k, air);
        }
    }
    const Dir side = turn(out, 1);
    world.set(fx + dx(side) * 2, lot.y + 1, fz + dz(side) * 2, world.id("water_cauldron[level=1]"));
    world.set(fx + dx(side) * 3, lot.y + 1, fz + dz(side) * 3, world.id("cauldron"));
    world.set(fx - dx(side) * 2, lot.y + 1, fz - dz(side) * 2, world.id("chest[facing=" + std::string(name_of(out)) + "]"));
}

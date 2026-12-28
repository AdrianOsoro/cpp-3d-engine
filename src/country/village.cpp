// The middle of a village: a cobbled square where its roads meet, and round it the church, the inn, the school, the shop
// and the village hall.
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <numbers>
#include <vector>

#include "building/culture.hpp"
#include "building/house.hpp"
#include "building/style.hpp"
#include "country/groundwork.hpp"
#include "detail/nature.hpp"

namespace {

constexpr int kSquare = 21;        // its radius
constexpr double kSquareRoads = 3; // features keep this far from the roads through it

// Buildings here have their door at u = 0, v = 0 and reach ahead from there.
struct Footprint {
    int deep;       // u from 0 to deep - 1
    int half_wide;  // v from -half_wide to half_wide
};

void feature_well(const Plot& p) {
    for (int u = -2; u <= 2; ++u) {
        for (int v = -2; v <= 2; ++v) {
            const int a = std::max(std::abs(u), std::abs(v));
            p.put(u, 0, v, a == 0 ? "water[level=0]" : "stone_bricks");
            if (a == 0) {
                for (int h = -1; h > -5; --h) {
                    p.put(u, h, v, "water[level=0]");
                }
            }
            if (a == 1) {
                p.put(u, 1, v, std::abs(u) == std::abs(v) ? "stone_bricks" : "stone_brick_slab[type=top]");
            }
            if (std::abs(u) == 1 && std::abs(v) == 1) {
                p.put(u, 2, v, "dark_oak_fence");
                p.put(u, 3, v, "dark_oak_fence");
            }
        }
    }
    for (int i = -2; i <= 2; ++i) {
        p.put(i, 4, -2, p.facing("dark_oak_stairs", Way::right, "half=bottom"));
        p.put(i, 4, 2, p.facing("dark_oak_stairs", Way::left, "half=bottom"));
        p.put(i, 5, -1, p.facing("dark_oak_stairs", Way::right, "half=bottom"));
        p.put(i, 5, 1, p.facing("dark_oak_stairs", Way::left, "half=bottom"));
        p.put(i, 5, 0, "dark_oak_planks");
        p.put(i, 6, 0, "dark_oak_slab[type=bottom]");
    }
    p.put(0, 4, 0, "iron_chain[axis=y]");
    p.put(0, 3, 0, "iron_chain[axis=y]");
    p.put(0, 2, 0, "cauldron");
}

void feature_tree(const Plot& p, Rng& rng) {
    for (int u = -2; u <= 2; ++u) {
        for (int v = -2; v <= 2; ++v) {
            if (std::abs(u) + std::abs(v) < 4) {
                p.put(u, 0, v, "grass_block[snowy=false]");
            }
        }
    }
    grow_tree(p.world(), p.x(0, 0), p.y() + 1, p.z(0, 0), rng.chance(0.4) ? Tree::cherry : Tree::oak, Rng(rng.bits()));
    bench(p.at(3, 0, -1, Way::ahead));
    bench(p.at(-3, 0, 1, Way::back));
}

void feature_stall(const Plot& p, Rng& rng) {
    static constexpr std::array kCloth{"red", "yellow", "green", "blue", "orange"};
    static constexpr std::array kGoods{"melon", "pumpkin", "hay_block[axis=y]", "barrel[facing=up,open=false]", "decorated_pot[cracked=false,facing=north,waterlogged=false]", "honeycomb_block"};
    const std::string_view colour = rng.of(kCloth);
    for (int v = -2; v <= 2; ++v) {
        for (int u = 0; u <= 3; ++u) {
            p.put(u, 4, v, std::format("{}_wool", (v + 10) % 2 == 0 ? colour : std::string_view("white")));
        }
        p.put(1, 1, v, "spruce_slab[type=top]");
        if (v % 2 != 0) {
            p.put(1, 2, v, "cake[bites=0]");
        }
        p.put(3, 1, v, rng.of(kGoods));
    }
    for (const int v : {-2, 2}) {
        for (const int u : {0, 3}) {
            p.box(u, 1, v, u, 3, v, "oak_fence");
        }
    }
}

void feature_monument(const Plot& p) {
    for (int u = -2; u <= 2; ++u) {
        for (int v = -2; v <= 2; ++v) {
            p.put(u, 1, v, std::max(std::abs(u), std::abs(v)) == 2 ? "polished_andesite_slab[type=bottom]" : "polished_andesite");
        }
    }
    p.box(0, 2, 0, 0, 3, 0, "chiseled_stone_bricks");
    p.box(0, 4, 0, 0, 8, 0, "polished_diorite");
    p.put(0, 9, 0, "andesite_wall");
    p.put(0, 10, 0, "lantern[hanging=false]");
    for (const auto& [u, v] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
        p.put(u, 2, v, "potted_red_tulip");
    }
}

// Nave, tower with a spire over the door, pointed windows and an altar.
void church(const Plot& p) {
    World& w = p.world();
    const Mix stone = w.mix({{"stone_bricks", 5}, {"cobblestone", 2}, {"andesite", 2}, {"mossy_cobblestone", 1}});
    constexpr int kNave = 24, kHalf = 5, kWall = 7;
    for (int u = 5; u <= kNave; ++u) {
        for (int v = -kHalf; v <= kHalf; ++v) {
            const bool end = u == kNave || u == 5, side = std::abs(v) == kHalf;
            p.put(u, 0, v, end || side ? stone : Mix(w.id(std::abs(v) <= 1 ? "red_wool" : "spruce_planks")));
            for (int h = 1; h <= kWall; ++h) {
                const bool window = side && u % 4 == 0 && u < kNave && h >= 3 && h <= 5;
                p.put(u, h, v, window ? Mix(w.id(u % 8 == 0 ? "light_blue_stained_glass_pane" : "yellow_stained_glass_pane")) : end || side ? stone : Mix(air));
            }
        }
        if (u % 4 == 2 && u < kNave) {
            // Buttresses between the windows.
            for (const int side : {-1, 1}) {
                p.box(u, 1, side * (kHalf + 1), u, 4, side * (kHalf + 1), stone);
                p.put(u, 5, side * (kHalf + 1), p.facing("stone_brick_stairs", side > 0 ? Way::left : Way::right, "half=bottom"));
            }
        }
    }
    for (int i = 0; i <= kHalf + 1; ++i) {
        for (int u = 5; u <= kNave + 1; ++u) {
            const int h = kWall + i;
            p.put(u, h, -kHalf - 1 + i, p.facing("deepslate_tile_stairs", Way::right, "half=bottom"));
            p.put(u, h, kHalf + 1 - i, p.facing("deepslate_tile_stairs", Way::left, "half=bottom"));
            if (i == kHalf + 1) {
                p.put(u, h, 0, "deepslate_tiles");
                p.put(u, h + 1, 0, "deepslate_tile_slab[type=bottom]");
            }
            if (u == kNave || u == 5) {
                for (int v = -kHalf + i; v <= kHalf - i; ++v) {
                    p.put(u, h, v, u == kNave && i == 1 && v == 0 ? Mix(w.id("magenta_stained_glass")) : stone);
                }
            }
        }
    }
    // A round-headed window behind the altar.
    p.box(kNave, 3, -1, kNave, 6, 1, "orange_stained_glass");
    p.box(kNave - 2, 1, -1, kNave - 2, 1, 1, "smooth_quartz");
    p.put(kNave - 2, 2, 0, "candle[candles=3,lit=true,waterlogged=false]");
    p.box(kNave - 3, 0, -4, kNave - 1, 0, 4, "polished_diorite");
    for (int u = 9; u <= kNave - 5; u += 2) {
        for (int v = -4; v <= 4; ++v) {
            if (std::abs(v) > 1) {
                p.put(u, 1, v, p.facing("spruce_stairs", Way::back, "half=bottom"));
            }
        }
        if (u % 6 == 3) {
            p.put(u, kWall + 3, 0, "iron_chain[axis=y]");
            p.put(u, kWall + 4, 0, "iron_chain[axis=y]");
            p.put(u, kWall + 5, 0, "iron_chain[axis=y]");
            p.put(u, kWall + 2, 0, "lantern[hanging=true]");
        }
    }

    constexpr int kTower = 16;
    for (int u = 0; u <= 6; ++u) {
        for (int v = -3; v <= 3; ++v) {
            const bool corner = (u == 0 || u == 6) && std::abs(v) == 3, wall = u == 0 || u == 6 || std::abs(v) == 3;
            p.put(u, 0, v, stone);
            for (int h = 1; h <= kTower; ++h) {
                const bool louvre = wall && !corner && h >= 12 && h <= 14 && (u == 3 || v == 0 || std::abs(v) == 1 || u == 2 || u == 4);
                p.put(u, h, v, louvre ? Mix(w.id("dark_oak_fence")) : wall ? (corner ? Mix(w.id("polished_andesite")) : stone) : h == 10 || h == kTower ? Mix(w.id("spruce_planks")) : Mix(air));
            }
            if (wall && (u + v + 10) % 2 == 0) {
                p.put(u, kTower + 1, v, "stone_brick_wall");
            }
        }
    }
    for (int i = 0; i < 11; ++i) {
        const double r = 3.2 * (1 - i / 11.0);
        for (int u = -3; u <= 3; ++u) {
            for (int v = -3; v <= 3; ++v) {
                if (std::abs(u) + std::abs(v) * 0.4 <= r && std::abs(v) + std::abs(u) * 0.4 <= r) {
                    p.put(3 + u, kTower + 1 + i, v, "deepslate_tiles");
                }
            }
        }
    }
    p.put(3, kTower + 12, 0, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
    p.put(3, 13, 0, "bell[attachment=ceiling,facing=north,powered=false]");
    p.put(3, 14, 0, "spruce_planks");
    p.box(3, 14, -2, 3, 14, 2, "spruce_planks");
    // The way in, right through the tower.
    for (const int u : {0, 5, 6}) {
        p.box(u, 1, -1, u, 3, 1, "air");
        p.put(u, 4, 0, "air");
        p.put(u, 4, -1, p.facing("stone_brick_stairs", Way::left, "half=top"));
        p.put(u, 4, 1, p.facing("stone_brick_stairs", Way::right, "half=top"));
    }
    // A clock over the door.
    p.box(-1, 8, -1, -1, 10, 1, "smooth_quartz");
    p.put(-1, 9, 0, "black_concrete");
    // Graves.
    for (int u = 9; u <= 21; u += 4) {
        for (const int side : {-1, 1}) {
            p.put(u, 1, side * 9, u % 8 == 1 ? "stone_brick_wall" : "mossy_cobblestone_wall");
            const bool flower = u % 3 == 0;
            p.put(u + 1, 1, side * 9, flower ? "poppy" : "air");
            if (flower) {
                p.put(u + 1, 0, side * 9, "grass_block[snowy=false]");  // in dry country it would stand on sand
            }
        }
    }
}

// Long and low, many windows, a bell, desks in rows, and a yard to play in.
void school(const Plot& p) {
    World& w = p.world();
    const Mix brick = w.mix({{"bricks", 6}, {"granite", 1}}), plaster(w.id("white_terracotta"));
    constexpr int kDeep = 12, kHalf = 13, kWall = 5;
    for (int u = 0; u < kDeep; ++u) {
        for (int v = -kHalf; v <= kHalf; ++v) {
            const bool end = std::abs(v) == kHalf, face = u == 0 || u == kDeep - 1, divide = std::abs(v) == 3;
            const bool window = (face && !end && std::abs(v) > 3 && (v + 30) % 4 != 0) || (end && u % 3 != 0 && !face);
            p.put(u, 0, v, end || face ? brick : Mix(w.id("birch_planks")));
            for (int h = 1; h <= kWall; ++h) {
                p.put(u, h, v, (end || face) ? (window && h >= 2 && h <= 4 ? Mix(w.id("glass_pane")) : h == 1 || h == kWall ? brick : plaster) : divide ? plaster : Mix(air));
            }
            p.put(u, kWall + 1, v, "birch_planks");
        }
    }
    for (int i = 0; i <= kDeep / 2; ++i) {
        for (int v = -kHalf - 1; v <= kHalf + 1; ++v) {
            p.put(i - 1, kWall + 1 + i, v, p.facing("brick_stairs", Way::ahead, "half=bottom"));
            p.put(kDeep - i, kWall + 1 + i, v, p.facing("brick_stairs", Way::back, "half=bottom"));
            if (std::abs(v) == kHalf) {
                for (int u = i; u < kDeep - i; ++u) {
                    p.put(u, kWall + 1 + i, v, plaster);
                }
            }
        }
    }
    // The bell turret.
    const int top = kWall + 1 + kDeep / 2;
    p.box(5, top, -1, 6, top + 1, 1, "white_terracotta");
    for (const int v : {-1, 1}) {
        p.box(5, top + 2, v, 6, top + 3, v, "birch_fence");
    }
    p.put(5, top + 3, 0, "bell[attachment=ceiling,facing=north,powered=false]");
    p.box(5, top + 4, -1, 6, top + 4, 1, "deepslate_tiles");
    p.box(5, top + 5, 0, 6, top + 5, 0, "deepslate_tile_slab[type=bottom]");
    // The door and the doors to both classrooms.
    p.box(0, 1, -1, 0, 3, 1, "air");
    for (const int side : {-1, 1}) {
        p.box(5, 1, side * 3, 6, 2, side * 3, "air");
        for (int v = 5; v <= 11; v += 3) {
            for (const int u : {3, 5, 8}) {
                p.put(u, 1, side * v, "birch_slab[type=top]");
                p.put(u, 1, side * v - side, p.facing("birch_stairs", side > 0 ? Way::left : Way::right, "half=bottom"));
            }
        }
        // Blackboard and globe at the far end.
        p.box(4, 2, side * (kHalf - 1), 7, 3, side * (kHalf - 1), "black_concrete");
        p.put(9, 1, side * (kHalf - 1), "bookshelf");
        p.put(9, 2, side * (kHalf - 1), "bookshelf");
        p.put(2, 1, side * (kHalf - 1), "lectern[facing=north,has_book=true,powered=false]");
        p.put(5, kWall, side * 8, "lantern[hanging=true]");
    }
    p.put(5, kWall, 0, "lantern[hanging=true]");
    // The yard behind: hopscotch, a climbing frame, a goal.
    for (int u = kDeep; u < kDeep + 13; ++u) {
        for (int v = -kHalf; v <= kHalf; ++v) {
            const bool edge = u == kDeep + 12 || std::abs(v) == kHalf;
            if (edge) {
                p.put(u, 1, v, "birch_fence");
            } else if (u > kDeep) {
                p.put(u, 0, v, v < 0 ? "light_gray_concrete" : "grass_block[snowy=false]");
            }
        }
    }
    p.box(kDeep - 1, 1, 0, kDeep - 1, 2, 0, "air");
    for (int i = 0; i < 6; ++i) {
        p.put(kDeep + 3 + i, 0, -10, i % 2 == 0 ? "yellow_concrete" : "light_blue_concrete");
    }
    p.box(kDeep + 11, 1, -7, kDeep + 11, 2, -7, "white_concrete");
    p.box(kDeep + 11, 1, -3, kDeep + 11, 2, -3, "white_concrete");
    p.box(kDeep + 11, 3, -7, kDeep + 11, 3, -3, "white_concrete");
    for (const int u : {kDeep + 4, kDeep + 8}) {
        for (const int v : {4, 8}) {
            p.box(u, 1, v, u, 3, v, "stripped_oak_log[axis=y]");
        }
    }
    p.box(kDeep + 4, 4, 4, kDeep + 8, 4, 8, "iron_bars");
    p.box(kDeep + 4, 1, 6, kDeep + 4, 3, 6, p.facing("ladder", Way::back, "waterlogged=false"));
    p.box(kDeep + 5, 1, 6, kDeep + 5, 3, 6, "oak_planks");
}

struct Wanted {
    Footprint size;
    std::function<void(const Plot&, std::uint64_t)> build;
};

}  // namespace

void plan_village(Groundwork& works) {
    const auto village = works.atlas.village(works.region_x(), works.region_z());
    if (!village) {
        return;
    }
    Rng rng(hash_at(stream_seed(works.atlas.seed(), "village centre"), works.region_x(), 0, works.region_z()));
    const Plot middle(works.world, static_cast<int>(std::floor(village->x)), static_cast<int>(village->ground), static_cast<int>(std::floor(village->z)), Dir::north);

    const culture::Culture kind = culture::culture_at(works.atlas, village->x, village->z);
    const bool own_culture = kind != culture::Culture::timber;

    // The square follows the ground's level and leaves the roads as they are.
    for (int u = -kSquare - 8; u <= kSquare + 8; ++u) {
        for (int v = -kSquare - 8; v <= kSquare + 8; ++v) {
            const int x = middle.x(u, v), z = middle.z(u, v);
            const double d = std::hypot(u, v);
            if (!works.inside(x, z) || works.on_road(x, z) || works.is_used(x, z)) {
                continue;
            }
            float& h = works.height(x - works.world.x0(), z - works.world.z0());
            const double away = std::max(0.0, d - kSquare) * 0.7;
            h = static_cast<float>(std::clamp(static_cast<double>(h), middle.y() - away, middle.y() + away));
            if (d <= kSquare) {
                works.used(x - works.world.x0(), z - works.world.z0()) = 1;
            }
        }
    }
    const std::uint64_t own = rng.bits();
    works.later.push_back([&works, middle, own, kind, own_culture] {
        Rng dice(own);
        World& w = middle.world();
        const culture::Manners manners = culture::manners_of(w, kind);
        const Mix cobbles = own_culture ? manners.path : w.mix({{"cobblestone", 4}, {"stone_bricks", 2}, {"andesite", 2}, {"gravel", 1}, {"mossy_cobblestone", 1}});
        for (int u = -kSquare; u <= kSquare; ++u) {
            for (int v = -kSquare; v <= kSquare; ++v) {
                const int x = middle.x(u, v), z = middle.z(u, v);
                if (std::hypot(u, v) <= kSquare && works.inside(x, z) && !works.on_road(x, z)) {
                    w.set(x, middle.y(), z, cobbles.at(x, middle.y(), z));
                    // Where a road's bank fell away beneath the edge of the square.
                    for (int y = middle.y() - 1; y > bottom_y && w.get(x, y, z) == air; --y) {
                        w.set(x, y, z, w.id("cobblestone"));
                    }
                }
            }
        }
        // One thing in each gap between the roads.
        const int first = dice.pick(0, 3);
        int placed = 0;
        for (int i = 0; i < 32; ++i) {
            const double angle = i * std::numbers::pi / 16, r = i % 2 == 0 ? 13 : 15;
            const int u = static_cast<int>(std::lround(std::cos(angle) * r)), v = static_cast<int>(std::lround(std::sin(angle) * r));
            bool open = true;
            const int reach = own_culture && placed == 0 ? culture::kCentreReach : 4;
            for (int a = -reach; a <= reach && open; ++a) {
                for (int b = -reach; b <= reach && open; ++b) {
                    open = !works.on_road(middle.x(u + a, v + b), middle.z(u + a, v + b), a * a + b * b < 10 ? static_cast<float>(kSquareRoads) - 2 : 0) && middle.get(u + a, 1, v + b) == air;
                }
            }
            if (!open) {
                continue;
            }
            const Way out = std::abs(u) > std::abs(v) ? (u > 0 ? Way::ahead : Way::back) : (v > 0 ? Way::right : Way::left);
            const Plot spot = middle.at(u, 0, v, out);
            if (own_culture) {
                // The piece that this culture puts in the middle of its villages, then trees and stalls.
                if (placed == 0) {
                    culture::build_centre(w, spot.x(0, 0), spot.y(), spot.z(0, 0), spot.dir(Way::back), kind, dice.bits());
                } else if (placed % 2 == 1) {
                    feature_stall(spot, dice);
                } else {
                    feature_tree(spot, dice);
                }
                ++placed;
                continue;
            }
            switch ((first + placed++) % 4) {
                case 0: feature_well(spot); break;
                case 1: feature_tree(spot, dice); break;
                case 2: feature_stall(spot, dice); break;
                default: feature_monument(spot); break;
            }
        }
        // Lamps round the square.
        for (int i = 0; own_culture && i < 12; ++i) {
            const double angle = (i + 0.5) * std::numbers::pi / 6;
            const int u = static_cast<int>(std::lround(std::cos(angle) * (kSquare - 2))), v = static_cast<int>(std::lround(std::sin(angle) * (kSquare - 2)));
            const int x = middle.x(u, v), z = middle.z(u, v);
            if (!works.inside(x, z) || works.on_road(x, z, 2) || middle.get(u, 0, v) == air || middle.get(u, 1, v) != air || middle.get(u, 4, v) != air) {
                continue;
            }
            for (int h = 1; h <= 3; ++h) {
                middle.put(u, h, v, manners.post);
            }
            middle.put(u, 4, v, manners.light);
        }
    });

    // Public buildings on the nearest free plots that open onto a road or the square.
    const auto house = [](District district, Trade trade, int half, int deep) {
        return Wanted{{deep, half}, [=](const Plot& p, std::uint64_t seed) {
            World& w = p.world();
            const int ax = p.x(0, -half), az = p.z(0, -half), bx = p.x(deep - 1, half), bz = p.z(deep - 1, half);
            const Lot lot{std::min(ax, bx), std::min(az, bz), std::max(ax, bx), std::max(az, bz), p.y(), p.dir(Way::back), district};
            for (const Style& style : styles_for(w, district, lot.width(), lot.depth())) {
                if (style.trade == trade) {
                    build_house(w, lot, style, Rng(seed));
                    return;
                }
            }
        }};
    };
    const auto home = [&](culture::Role role) {
        const culture::Size size = culture::lot_size(kind, role, rng);
        const int half = size.width / 2, deep = size.depth;
        return Wanted{{deep, half}, [=](const Plot& p, std::uint64_t seed) {
            const int ax = p.x(0, -half), az = p.z(0, -half), bx = p.x(deep - 1, half), bz = p.z(deep - 1, half);
            const Lot lot{std::min(ax, bx), std::min(az, bz), std::max(ax, bx), std::max(az, bz), p.y(), p.dir(Way::back), District::market};
            culture::build(p.world(), lot, kind, role, seed);
        }};
    };
    const Wanted lessons{{25, 14}, [](const Plot& p, std::uint64_t) { school(p); }};
    std::vector<Wanted> wanted;
    if (own_culture) {
        for (const culture::Role role : {culture::Role::hall, culture::Role::inn, culture::Role::shop, culture::Role::rich_house}) {
            wanted.push_back(home(role));
        }
        wanted.insert(wanted.begin() + 2, lessons);
    } else {
        wanted = {
            {{26, 10}, [](const Plot& p, std::uint64_t) { church(p); }},
            house(District::market, Trade::tavern, 7, 14),
            lessons,
            house(District::market, Trade::merchant, 5, 11),
            house(District::cathedral, Trade::chapterhouse, 7, 13),
        };
    }
    for (const Wanted& what : wanted) {
        bool done = false;
        for (int r = 12; r <= 84 && !done; r += 3) {
            const int turns = r * 2;
            const double start = unit_at(own, r, 0, what.size.deep) * 6.28;
            for (int i = 0; i < turns && !done; ++i) {
                const double angle = start + i * 2 * std::numbers::pi / turns;
                const int x = static_cast<int>(village->x + std::cos(angle) * r), z = static_cast<int>(village->z + std::sin(angle) * r);
                for (const Dir in : all_dirs) {
                    // Its front must be close to a road or the square, and level with it.
                    int front = 0;
                    for (int step = 2; step <= 7 && front == 0; ++step) {
                        const int fx = x - dx(in) * step, fz = z - dz(in) * step;
                        if (works.on_road(fx, fz) || (works.inside(fx, fz) && std::hypot(fx - village->x, fz - village->z) < kSquare - 1)) {
                            front = step;
                        }
                    }
                    if (front == 0) {
                        continue;
                    }
                    const Plot plot(works.world, x, works.ground(x - dx(in) * front, z - dz(in) * front), z, in);
                    if (works.is_free(plot, 0, -what.size.half_wide, what.size.deep - 1, what.size.half_wide, 5, 2)) {
                        works.level(plot, -1, -what.size.half_wide - 1, what.size.deep, what.size.half_wide + 1);
                        const std::uint64_t seed = rng.bits();
                        works.later.push_back([&works, plot, seed, front, kind, own_culture, build = what.build] {
                            build(plot, seed);
                            const Mix path = own_culture ? culture::manners_of(plot.world(), kind).path : plot.world().mix({{"gravel", 2}, {"cobblestone", 1}, {"andesite", 1}});
                            for (int u = -front; u < 0; ++u) {
                                for (int v = -1; v <= 1; ++v) {
                                    const int px = plot.x(u, v), pz = plot.z(u, v);
                                    if (works.inside(px, pz) && !works.on_road(px, pz) && plot.get(u, 0, v) != air && plot.get(u, -1, v) != air && plot.get(u, 1, v) == air) {
                                        plot.put(u, 0, v, path);
                                    }
                                }
                            }
                        });
                        done = true;
                        break;
                    }
                }
            }
        }
    }
}

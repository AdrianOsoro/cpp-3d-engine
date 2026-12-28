// The yard of a farm and the buildings round it: house, barn, sheds, sties, silos, and what lies about between them.
#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <string>

#include "building/house.hpp"
#include "building/style.hpp"
#include "country/farm_kit.hpp"
#include "country/farm_yard.hpp"
#include "detail/nature.hpp"

namespace {

constexpr int kFrontMargin = 3, kSideMargin = 2, kBetween = 2;

Placed sized(Piece piece) {
    switch (piece) {
        using enum Piece;
        case house: return {piece, 15, 12};
        case great_barn: return {piece, 21, 14};
        case cow_shed: return {piece, 21, 11};
        case dairy_hall: return {piece, 33, 13};
        case pig_sty: return {piece, 15, 10};
        case coop: return {piece, 12, 9};
        case stable: return {piece, 19, 9};
        case sheep_fold: return {piece, 17, 10};
        case machine_shed: return {piece, 23, 10};
        case silos: return {piece, 16, 9};
        case grain_bins: return {piece, 23, 11};
        case kitchen_garden: return {piece, 13, 9};
        case dung_heap: return {piece, 8, 7};
        case wood_store: return {piece, 9, 6};
        case courtyard_well: return {piece, 7, 7};
        case winery: return {piece, 25, 15};
        case press_barn: return {piece, 15, 11};
        case windmill: return {piece, 17, 15};
        case glasshouse: return {piece, 12, 21};
        case potting_shed: return {piece, 11, 9};
        case nursery_beds: return {piece, 23, 15};
        case fish_pond: return {piece, 25, 17};
        case smokehouse: return {piece, 11, 9};
        case shop: return {piece, 19, 11};
        case market_hall: return {piece, 29, 13};
        case beehives: return {piece, 9, 6};
        case haystack: return {piece, 9, 8};
    }
    return {piece, 9, 9};
}

// ---- Materials ----

Stuff stuff_for(World& w, FarmKind kind, Climate climate, std::uint64_t seed) {
    const auto pick = seed % 3;
    const Mix cobble = w.mix({{"cobblestone", 5}, {"stone", 1}, {"andesite", 2}, {"mossy_cobblestone", 1}});
    const Mix concrete = w.mix({{"light_gray_concrete", 5}, {"smooth_stone", 2}});
    const Mix straw = w.mix({{"packed_mud", 5}, {"coarse_dirt", 3}, {"spruce_planks", 0.7}});
    if (climate == Climate::dry) {
        return {w.mix({{"cut_sandstone", 4}, {"smooth_sandstone", 2}, {"sandstone", 1}}), w.mix({{"white_terracotta", 4}, {"calcite", 1}, {"smooth_sandstone", 2}}),
                w.mix({{"bricks", 4}, {"terracotta", 2}, {"granite", 1}}), w.mix({{"terracotta", 3}, {"packed_mud", 2}}),
                "sandstone_stairs", "brick_stairs", "brick_slab", "acacia_stairs", "acacia_slab", "stripped_oak_log", "acacia", "acacia_fence"};
    }
    if (kind == FarmKind::dairy || (kind == FarmKind::grain && pick == 0)) {
        return {concrete, w.mix({{"white_concrete", 5}, {"white_terracotta", 1}}), w.mix({{"gray_concrete", 5}, {"light_gray_concrete", 1}, {"cyan_terracotta", 1}}), concrete,
                "stone_brick_stairs", "gray_concrete_stairs", "gray_concrete_slab", "polished_andesite_stairs", "polished_andesite_slab", "stripped_spruce_log", "spruce", "iron_bars"};
    }
    if (kind == FarmKind::hill) {
        return {cobble, w.mix({{"stone", 3}, {"cobblestone", 3}, {"andesite", 2}, {"tuff", 1}}), w.mix({{"deepslate_tiles", 6}, {"cobbled_deepslate", 1}}), w.mix({{"cobblestone", 3}, {"andesite", 2}, {"packed_mud", 1}}),
                "cobblestone_stairs", "deepslate_tile_stairs", "deepslate_tile_slab", "spruce_stairs", "spruce_slab", "spruce_log", "spruce", "spruce_fence"};
    }
    if (kind == FarmKind::winery) {
        return {w.mix({{"stone_bricks", 6}, {"mossy_stone_bricks", 1}, {"andesite", 1}}), w.mix({{"smooth_sandstone", 4}, {"birch_planks", 1}, {"end_stone_bricks", 1}}), w.mix({{"bricks", 5}, {"granite", 1}}),
                w.mix({{"polished_andesite", 2}, {"stone_bricks", 2}}), "stone_brick_stairs", "brick_stairs", "brick_slab", "dark_oak_stairs", "dark_oak_slab", "dark_oak_log", "dark_oak", "dark_oak_fence"};
    }
    if (climate == Climate::cold || kind == FarmKind::grain || pick == 0) {
        // The red barn with white trim.
        return {cobble, w.mix({{"mangrove_planks", 5}, {"stripped_mangrove_wood", 2}}), w.mix({{"deepslate_tiles", 5}, {"deepslate_bricks", 1}}), straw,
                "cobblestone_stairs", "deepslate_tile_stairs", "deepslate_tile_slab", "birch_stairs", "birch_slab", "stripped_birch_log", "mangrove", "spruce_fence"};
    }
    if (pick == 1) {
        return {cobble, w.mix({{"spruce_planks", 4}, {"stripped_spruce_wood", 1}, {"dark_oak_planks", 1}}), w.mix({{"bricks", 5}, {"granite", 1}, {"terracotta", 0.5}}), straw,
                "cobblestone_stairs", "brick_stairs", "brick_slab", "dark_oak_stairs", "dark_oak_slab", "dark_oak_log", "spruce", "oak_fence"};
    }
    return {cobble, w.mix({{"bricks", 5}, {"granite", 1}, {"terracotta", 1}}), w.mix({{"spruce_planks", 5}, {"stripped_spruce_wood", 1}}), straw,
            "cobblestone_stairs", "spruce_stairs", "spruce_slab", "dark_oak_stairs", "dark_oak_slab", "dark_oak_log", "spruce", "oak_fence"};
}

Style farmhouse(World& w, FarmKind kind, Climate climate, const Stuff& stuff, Rng& rng) {
    Materials m;
    m.base = stuff.base;
    m.base_stairs = stuff.base_stairs;
    m.base_slab = stuff.base_stairs == "sandstone_stairs" ? "sandstone_slab" : stuff.base_stairs == "stone_brick_stairs" ? "stone_brick_slab" : "cobblestone_slab";
    m.base_wall = stuff.base_stairs == "sandstone_stairs" ? "sandstone_wall" : stuff.base_stairs == "stone_brick_stairs" ? "stone_brick_wall" : "cobblestone_wall";
    m.wall = climate == Climate::dry ? stuff.wall : kind == FarmKind::hill ? w.mix({{"stone", 2}, {"cobblestone", 2}, {"andesite", 2}})
             : climate == Climate::cold ? w.mix({{"stripped_spruce_wood", 3}, {"spruce_planks", 1}})
             : rng.chance(0.5)          ? w.mix({{"white_terracotta", 4}, {"calcite", 2}, {"mushroom_stem", 1}})
                                        : w.mix({{"bricks", 6}, {"granite", 1}, {"terracotta", 1}});
    m.post = stuff.post.ends_with("_log") ? stuff.post : "oak_log";
    m.trim_stairs = stuff.trim_stairs;
    m.trim_slab = stuff.trim_slab;
    m.wood = climate == Climate::dry ? "acacia" : "spruce";
    m.planks = m.wood + "_planks";
    m.roof = stuff.roof;
    m.roof_stairs = stuff.roof_stairs;
    m.roof_slab = stuff.roof_slab;
    m.roof_trim_stairs = stuff.trim_stairs;
    m.roof_trim_slab = stuff.trim_slab;
    Style style{};
    style.trade = Trade::shack;  // its ground floor is a big kitchen
    style.materials = m;
    style.min_floors = climate == Climate::dry ? 1 : 2;
    style.max_floors = 2;
    style.ground_height = 5;
    style.upper_height = 4;
    style.timber = climate == Climate::mild && kind != FarmKind::hill && kind != FarmKind::dairy;
    style.shutters = 0.7;
    style.flowers = 0.7;
    style.balconies = 0;
    style.roofs = {Roof::gable};
    style.pitch = Pitch::normal;
    return style;
}

// ---- Animals under a roof ----

// Stalls in a row along u, two deep, with the manger against the wall at `manger_v`.
void stall_row(Piecework& p, int from, int to, int manger_v, Side wall, Beast beast, bool milking) {
    const int in = -dv(wall);
    int n = 0;
    for (int u = from; u <= to; ++u) {
        const bool rail = (u - from) % 3 == 2;
        p.f.put(u, 1, manger_v, n % 2 == 0 && !rail ? "composter[level=5]" : "hay_block[axis=x]");
        if (rail) {
            p.f.put(u, 1, manger_v + in, p.stuff.rail);
            p.f.put(u, 1, manger_v + 2 * in, p.stuff.rail);
            ++n;
        } else if ((u - from) % 3 == 0) {
            p.f.put(u, 0, manger_v + in, "hay_block[axis=z]");
            p.f.put(u + 1, 0, manger_v + in, "hay_block[axis=x]");
            p.stall(beast, u, 1, manger_v + 2 * in, wall);
            if (milking && n % 3 == 1) {
                p.work(FarmWork::milking, u, 1, manger_v + 3 * in, wall);
            }
        }
    }
}

void build_great_barn(Piecework& p) {
    const Walls b{1, 1, p.width - 2, p.depth - 2, 6, Shape::gambrel, true};
    raise_shell(p, b);
    const int c = p.width / 2, back = b.v1 - 1;
    cut_opening(p, b, Side::front, c - 2, c + 1, 5);
    fold_doors(p, b, Side::front, c - 2, c + 1, 5);
    hang_door(p, b, Side::back, c);
    add_windows(p, b, Side::front, 3, 4);
    add_windows(p, b, Side::back, 3, 4);
    add_windows(p, b, Side::left, 3, 4);
    add_windows(p, b, Side::right, 3, 4);
    // Lofts over both ends, with the threshing floor open to the roof between them.
    constexpr int kLoft = 5;
    const int left = c - 4, right = c + 3;
    for (int v = b.v0 + 1; v <= back; ++v) {
        for (int u = b.u0 + 1; u <= b.u1 - 1; ++u) {
            if (u <= left || u >= right) {
                p.f.put(u, kLoft, v, p.planks());
                p.f.put(u, b.height, v, air);
                const bool rim = u == left || u == right;
                if (rim && v != back - 1) {
                    p.f.put(u, kLoft + 1, v, p.stuff.wood + "_fence");
                } else if (v <= back - 2 && !rim) {
                    // Hay fills the front of the loft, higher towards the gable.
                    const int high = std::min(3, std::abs(u - c) - 5 + (v % 2));
                    for (int k = 1; k <= high; ++k) {
                        if (p.f.get(u, kLoft + k, v) == air) {
                            p.f.put(u, kLoft + k, v, (u + v) % 3 == 0 ? "hay_block[axis=x]" : "hay_block[axis=y]");
                        }
                    }
                }
            } else {
                p.f.put(u, 0, v, p.planks());
            }
        }
    }
    for (const int u : {left, right}) {
        for (const int v : {b.v0 + 1, (b.v0 + b.v1) / 2, back - 1}) {
            for (int k = 1; k < kLoft; ++k) {
                p.f.put(u, k, v, p.log("y"));
            }
        }
        for (int k = 1; k <= kLoft; ++k) {
            p.f.put(u + (u == left ? 1 : -1), k, back - 1, p.f.facing("ladder", u == left ? Side::right : Side::left, "waterlogged=false"));
        }
    }
    // Below: bales on one side; sacks, barrels and tools on the other.
    for (int v = b.v0 + 1; v <= back; ++v) {
        for (int u = b.u0 + 1; u < left - 1; ++u) {
            const int high = u - b.u0 <= 2 ? 3 : p.rng.pick(1, 2);
            for (int k = 1; k <= high && !(v == back || u > left - 3); ++k) {
                p.f.put(u, k, v, (k + u) % 2 == 0 ? "hay_block[axis=x]" : "hay_block[axis=z]");
            }
        }
    }
    static constexpr std::array kGoods{"barrel[facing=up,open=false]", "white_wool", "composter[level=7]", "barrel[facing=north,open=false]", "smithing_table", "crafting_table"};
    for (int v = b.v0 + 1; v <= back; ++v) {
        if (p.rng.chance(0.75)) {
            p.f.put(b.u1 - 1, 1, v, p.rng.of(kGoods));
            if (p.rng.chance(0.4)) {
                p.f.put(b.u1 - 1, 2, v, "white_wool");
            }
        }
    }
    p.f.put(right + 2, 1, b.v0 + 1, p.f.facing("grindstone", Side::back, "face=floor"));
    p.f.put(right + 3, 1, b.v0 + 1, "smithing_table");
    p.park(Parking::Of::trailer, c - 1, (b.v0 + b.v1) / 2, Side::front);
    p.building("barn", c, 1, b.v0 + 2);
    p.building("hayloft", b.u0 + 2, kLoft + 1, back);
    p.building("grain loft", b.u1 - 2, kLoft + 1, back);
    p.work(FarmWork::forking_hay, left - 1, 1, back, Side::left);
    p.work(FarmWork::bagging_grain, b.u1 - 2, 1, (b.v0 + b.v1) / 2, Side::right);
    p.work(FarmWork::repairing, right + 2, 1, b.v0 + 2, Side::front);
}

void build_cow_shed(Piecework& p) {
    const Walls b{1, 1, p.width - 2, p.depth - 2, 4, Shape::gable, true};
    raise_shell(p, b);
    const int c = p.width / 2, aisle = (b.v0 + b.v1) / 2;
    cut_opening(p, b, Side::front, c - 1, c + 1, 3);
    fold_doors(p, b, Side::front, c - 1, c + 1, 3);
    hang_door(p, b, Side::right, aisle);
    for (const Side side : {Side::front, Side::back}) {
        add_windows(p, b, side, 2, 3);
    }
    stall_row(p, b.u0 + 1, c - 3, b.v1 - 1, Side::back, Beast::cow, true);
    stall_row(p, c + 1, b.u1 - 2, b.v1 - 1, Side::back, Beast::cow, true);
    stall_row(p, b.u0 + 1, c - 3, b.v0 + 1, Side::front, Beast::cow, true);
    stall_row(p, c + 3, b.u1 - 2, b.v0 + 1, Side::front, Beast::cow, true);
    // Milk stands in the middle, on the way out.
    p.f.put(c - 1, 1, b.v1 - 1, "powder_snow_cauldron[level=3]");
    p.f.put(c, 1, b.v1 - 1, "powder_snow_cauldron[level=2]");
    p.f.put(c - 2, 1, b.v1 - 1, "barrel[facing=up,open=false]");
    p.building("cow shed", c, 1, aisle);
    p.work(FarmWork::mucking_out, b.u0 + 1, 1, aisle, Side::right);
    p.work(FarmWork::feeding, b.u1 - 1, 1, aisle, Side::left);
}

void build_dairy_hall(Piecework& p) {
    const Walls b{1, 1, p.width - 2, p.depth - 2, 5, Shape::low, true};
    raise_shell(p, b);
    const int aisle = (b.v0 + b.v1) / 2, parlour = b.u0 + 10;
    for (const int from : {parlour + 4, b.u1 - 7}) {
        cut_opening(p, b, Side::front, from, from + 2, 4);
    }
    hang_door(p, b, Side::front, b.u0 + 5);
    cut_opening(p, b, Side::right, aisle - 1, aisle + 1, 4);
    // The long sides are mostly curtain: light and air for the cows.
    for (const Side side : {Side::front, Side::back}) {
        add_windows(p, b, side, 2, 4);
    }
    // A glass wall keeps the milking parlour apart.
    for (int v = b.v0 + 1; v < b.v1; ++v) {
        for (int y = 1; y < b.height; ++y) {
            if (v == aisle && y < 3) {
                continue;
            }
            p.f.put(parlour, y, v, y == 1 ? "white_concrete" : "glass_pane");
        }
    }
    for (int v = b.v0 + 1; v < b.v1; ++v) {
        for (int u = b.u0 + 1; u < parlour; ++u) {
            p.f.put(u, 0, v, (u + v) % 2 == 0 ? "white_concrete" : "light_gray_concrete");
        }
    }
    stall_row(p, b.u0 + 4, parlour - 2, b.v1 - 1, Side::back, Beast::cow, true);
    // The tank: polished steel, as big as a car.
    for (int u = b.u0 + 1; u <= b.u0 + 2; ++u) {
        for (int v = b.v1 - 3; v <= b.v1 - 1; ++v) {
            p.f.put(u, 1, v, "iron_block");
            p.f.put(u, 2, v, "iron_block");
            p.f.put(u, 3, v, "smooth_stone_slab[type=bottom]");
        }
    }
    p.f.put(b.u0 + 1, 1, b.v0 + 1, "water_cauldron[level=3]");
    p.f.put(b.u0 + 2, 1, b.v0 + 1, "barrel[facing=up,open=false]");
    // Cubicles down both sides of the feed passage.
    stall_row(p, parlour + 2, b.u1 - 2, b.v1 - 1, Side::back, Beast::cow, false);
    stall_row(p, parlour + 8, b.u1 - 9, b.v0 + 1, Side::front, Beast::cow, false);
    p.building("dairy hall", b.u1 - 5, 1, aisle);
    p.building("milking parlour", b.u0 + 5, 1, aisle);
    p.work(FarmWork::feeding, parlour + 6, 1, aisle, Side::right);
    p.work(FarmWork::mucking_out, b.u1 - 3, 1, aisle, Side::left);
}

void build_pig_sty(Piecework& p) {
    const Walls b{1, 5, p.width - 2, p.depth - 2, 3, Shape::low, true};
    raise_shell(p, b);
    const int c = p.width / 2;
    const Mix mud = p.climate == Climate::cold ? p.w.mix({{"packed_mud", 3}, {"coarse_dirt", 1}}) : p.w.mix({{"mud", 5}, {"packed_mud", 2}, {"coarse_dirt", 1}});
    const std::string wall = p.climate == Climate::dry ? "sandstone_wall" : "cobblestone_wall";
    // A passage in the middle for the farmer, and a pen on either side that reaches in under the roof.
    cut_opening(p, b, Side::front, c, c, 2);
    for (int v = 0; v < b.v1; ++v) {
        for (int u = 1; u <= b.u1; ++u) {
            if (std::abs(u - c) == 1) {
                if (p.f.get(u, 1, v) == air) {
                    p.f.put(u, 1, v, wall);
                }
            } else if (std::abs(u - c) > 1 && v < b.v0) {
                p.f.put(u, 0, v, mud);
                if (v == 0 || u == 1 || u == b.u1) {
                    p.f.put(u, 1, v, wall);
                }
            }
        }
        if (v < b.v0) {
            p.f.put(c, 0, v, p.stuff.base);
        }
    }
    int n = 0;
    for (const int middle : {(1 + c - 1) / 2, (c + 1 + b.u1) / 2}) {
        cut_opening(p, b, Side::front, middle, middle, 2);
        p.f.put(middle - 1, 1, 1, "water_cauldron[level=2]");
        p.f.put(middle + 1, 1, 1, "composter[level=6]");
        for (int u = middle - 2; u <= middle + 2; ++u) {
            if (u > b.u0 && u < b.u1 && std::abs(u - c) > 1) {
                p.f.put(u, 0, b.v1 - 1, "hay_block[axis=x]");
            }
        }
        p.stall(Beast::pig, middle, 1, 3, Side::front);
        p.stall(Beast::pig, middle - 1, 1, 2, Side::front);
        p.stall(Beast::pig, middle + 1, 1, b.v1 - 1, n++ == 0 ? Side::left : Side::right);
    }
    p.building("pig sty", c, 1, b.v0 + 1);
    p.work(FarmWork::feeding, c, 1, 2, Side::left);
}

void build_coop(Piecework& p) {
    const Walls b{1, 3, 6, p.depth - 2, 3, Shape::gable, false};
    raise_shell(p, b);
    hang_door(p, b, Side::front, 3);
    // Nests along one wall, perches across the other end.
    for (int v = b.v0 + 1; v < b.v1; ++v) {
        p.f.put(b.u0 + 1, 1, v, v % 2 == 0 ? "hay_block[axis=y]" : "composter[level=2]");
    }
    p.f.put(b.u1 - 1, 1, b.v1 - 1, p.stuff.wood + "_fence");
    p.f.put(b.u1 - 1, 2, b.v1 - 1, p.stuff.wood + "_slab[type=bottom]");
    // The run, with a hatch between.
    const int u0 = b.u1 + 1, u1 = p.width - 1;
    p.f.put(b.u1, 1, b.v0 + 2, air);
    p.f.put(b.u1, 2, b.v0 + 2, p.f.facing(p.stuff.wood + "_trapdoor", Side::right, "half=top,open=false,powered=false,waterlogged=false"));
    Pasture run{Beast::chicken, 6, {}};
    for (int v = 0; v <= b.v1; ++v) {
        for (int u = u0; u <= u1; ++u) {
            p.f.put(u, 0, v, (u * 7 + v * 5) % 4 == 0 ? "coarse_dirt" : "grass_block[snowy=false]");
            const bool edge = u == u0 || u == u1 || v == 0 || v == b.v1;
            for (int k = 1; k <= 3; ++k) {
                p.f.put(u, k, v, air);
            }
            if (edge && !(u == u0 && v >= b.v0)) {
                p.f.put(u, 1, v, p.stuff.wood + "_fence");
            }
        }
    }
    for (int v = b.v0; v <= b.v1; ++v) {
        p.f.put(u0, 1, v, v == b.v0 + 2 ? air : p.w.id(p.stuff.wood + "_fence"));
    }
    p.f.put(u1 - 1, 1, 1, "water_cauldron[level=1]");
    p.f.put(u0 + 1, 1, 1, "composter[level=1]");
    for (int v = 1; v < b.v1; ++v) {
        for (int u = u0 + 1; u < u1; ++u) {
            if (p.f.get(u, 1, v) == air) {
                run.ground.push_back(p.at(u, 1, v));
            }
        }
    }
    p.farms.pastures.push_back(std::move(run));
    p.building("chicken coop", b.u0 + 3, 1, b.v0 + 1);
    p.work(FarmWork::egg_collecting, b.u0 + 2, 1, b.v0 + 1, Side::left);
}

void build_stable(Piecework& p) {
    const Walls b{1, 2, p.width - 2, p.depth - 2, 4, Shape::gable, true};
    raise_shell(p, b);
    const int tack = b.u0 + 3;
    hang_door(p, b, Side::front, b.u0 + 2);
    for (int v = b.v0 + 1; v < b.v1; ++v) {
        for (int y = 1; y <= b.height; ++y) {
            p.f.put(tack + 1, y, v, y < b.height ? Mix(p.w.id(p.planks())) : Mix(p.w.id(p.beam(Side::back))));
        }
    }
    p.f.put(b.u0 + 1, 1, b.v1 - 1, p.f.facing("chest", Side::front, "type=single,waterlogged=false"));
    p.f.put(tack, 1, b.v1 - 1, "smithing_table");
    p.f.put(b.u0 + 1, 2, b.v1 - 1, "brown_carpet");
    p.building("tack room", b.u0 + 2, 1, b.v0 + 2);
    // Boxes, each with a half door to the yard.
    for (int from = tack + 2; from + 2 < b.u1; from += 4) {
        const int middle = from + 1;
        cut_opening(p, b, Side::front, middle, middle, 3);
        p.f.put(middle, 1, b.v0, p.f.facing(p.stuff.wood + "_fence_gate", Side::back, "in_wall=false,open=false,powered=false"));
        for (int v = b.v0 + 1; v < b.v1; ++v) {
            for (int u = from; u <= from + 2; ++u) {
                p.f.put(u, 0, v, (u + v) % 2 == 0 ? "hay_block[axis=x]" : "coarse_dirt");
            }
            if (from + 3 < b.u1) {
                p.f.put(from + 3, 1, v, p.planks());
                p.f.put(from + 3, 2, v, p.stuff.wood + "_fence");
            }
        }
        p.f.put(from, 1, b.v1 - 1, "hay_block[axis=y]");
        p.f.put(from + 2, 1, b.v1 - 1, "water_cauldron[level=3]");
        p.stall(p.climate == Climate::dry ? Beast::donkey : Beast::horse, middle, 1, b.v0 + 2, Side::front);
        p.building("horse box", middle, 1, b.v0 + 1);
    }
    p.work(FarmWork::grooming, tack + 3, 1, 1, Side::back);
}

void build_sheep_fold(Piecework& p) {
    const Walls b{1, 5, p.width - 2, p.depth - 2, 3, Shape::low, true};
    raise_shell(p, b);
    // Open along the front; the pen before it is walled with dry stone.
    const int c = p.width / 2;
    cut_opening(p, b, Side::front, b.u0 + 1, b.u1 - 1, 2);
    for (int u = b.u0 + 4; u < b.u1; u += 4) {
        p.f.put(u, 1, b.v0, p.log("y"));
        p.f.put(u, 2, b.v0, p.log("y"));
    }
    for (int v = 0; v < b.v0; ++v) {
        for (int u = b.u0; u <= b.u1; ++u) {
            p.f.put(u, 0, v, (u + 3 * v) % 5 < 2 ? "coarse_dirt" : "packed_mud");
            if (v == 0 || u == b.u0 || u == b.u1) {
                p.f.put(u, 1, v, (u * 5 + v) % 3 == 0 ? "mossy_cobblestone_wall" : "cobblestone_wall");
            }
        }
    }
    p.f.put(c, 1, 0, p.f.facing(p.stuff.wood + "_fence_gate", Side::back, "in_wall=true,open=false,powered=false"));
    for (int u = b.u0 + 1; u < b.u1; ++u) {
        p.f.put(u, 1, b.v1 - 1, u % 4 == 1 ? "water_cauldron[level=2]" : "hay_block[axis=x]");
    }
    Pasture fold{Beast::sheep, 8, {}};
    for (int v = 1; v < b.v1 - 1; ++v) {
        for (int u = b.u0 + 1; u < b.u1; ++u) {
            if (p.f.get(u, 1, v) == air) {
                fold.ground.push_back(p.at(u, 1, v));
            }
        }
    }
    p.farms.pastures.push_back(std::move(fold));
    p.building("sheep fold", c, 1, b.v0 + 1);
    p.work(FarmWork::herding, c, 1, 2, Side::back);
}

void build_machine_shed(Piecework& p) {
    const Walls b{1, 1, p.width - 2, p.depth - 2, 5, Shape::low, true};
    raise_shell(p, b);
    // Bays open to the yard, wide enough for a tractor; the last is a workshop.
    const int workshop = b.u1 - 5;
    cut_opening(p, b, Side::front, b.u0 + 1, workshop - 1, 4);
    for (int from = b.u0 + 1; from + 4 < workshop; from += 6) {
        if (from > b.u0 + 1) {
            for (int y = 1; y <= 4; ++y) {
                p.f.put(from - 1, y, b.v0, p.log("y"));
            }
        }
        p.park(from < b.u0 + 6 ? Parking::Of::tractor : Parking::Of::trailer, from + 2, (b.v0 + b.v1) / 2, Side::front);
    }
    for (int v = b.v0 + 1; v < b.v1; ++v) {
        if (v == b.v0 + 3) {
            continue;
        }
        for (int y = 1; y <= 3; ++y) {
            p.f.put(workshop, y, v, y == 1 ? p.stuff.base : Mix(p.w.id(p.planks())));
        }
    }
    hang_door(p, b, Side::front, b.u1 - 2);
    add_windows(p, b, Side::back, 3, 3);
    add_windows(p, b, Side::right, 2, 3);
    static constexpr std::array kTools{"smithing_table", "crafting_table", "blast_furnace[facing=north,lit=false]", "barrel[facing=up,open=false]", "barrel[facing=up,open=false]"};
    for (int u = workshop + 1; u < b.u1; ++u) {
        p.f.put(u, 1, b.v1 - 1, kTools[static_cast<std::size_t>(u - workshop - 1) % kTools.size()]);
    }
    p.f.put(b.u1 - 1, 1, b.v0 + 3, p.f.facing("anvil", Side::front));
    // Fuel and spare parts at the back of the bays.
    for (int u = b.u0 + 1; u < workshop; u += 5) {
        p.f.put(u, 1, b.v1 - 1, "barrel[facing=up,open=false]");
        p.f.put(u + 1, 1, b.v1 - 1, u % 2 == 0 ? "red_concrete" : "iron_block");
    }
    // A plough waits against the wall.
    const int pu = workshop - 2, pv = b.v1 - 1;
    p.f.put(pu, 1, pv, p.f.facing("grindstone", Side::front, "face=floor"));
    p.f.put(pu - 1, 1, pv, p.f.facing("stonecutter", Side::front));
    p.building("machine shed", b.u0 + 3, 1, b.v0 + 2);
    p.building("workshop", b.u1 - 2, 1, b.v0 + 2);
    p.work(FarmWork::repairing, workshop + 2, 1, b.v1 - 2, Side::back);
}

// A round tower from the ground up; returns nothing inside, since silos are full.
void raise_silo(Piecework& p, int cu, int cv, int radius, int height, const Mix& skin, const Mix& band, bool cone) {
    const double r = radius + 0.4;
    for (int v = cv - radius; v <= cv + radius; ++v) {
        for (int u = cu - radius; u <= cu + radius; ++u) {
            const double d = std::hypot(u - cu, v - cv);
            if (d > r) {
                continue;
            }
            for (int y = 0; y <= height; ++y) {
                p.f.put(u, y, v, y % 4 == 0 ? band : skin);
            }
            for (int k = 1; k <= radius + 1; ++k) {
                const double at = cone ? r - k * 1.0 : std::sqrt(std::max(0.0, r * r - k * k * 1.3));
                if (d <= at) {
                    p.f.put(u, height + k, v, band);
                }
            }
        }
    }
    p.f.put(cu, height + (cone ? radius + 1 : radius), cv, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
}

void build_silos(Piecework& p) {
    const bool modern = p.kind == FarmKind::dairy;
    const Mix skin = modern ? p.w.mix({{"green_concrete", 5}, {"green_terracotta", 1}}) : p.w.mix({{"light_gray_concrete", 3}, {"smooth_stone", 2}, {"andesite", 1}});
    const Mix band = modern ? p.w.mix({{"light_gray_concrete", 1}}) : p.w.mix({{"polished_andesite", 1}});
    raise_silo(p, 4, 4, 3, 13, skin, band, false);
    raise_silo(p, 11, 4, 3, modern ? 15 : 10, skin, band, false);
    // Ladders up the front, with a landing at the top of the lower one.
    for (int y = 1; y <= 13; ++y) {
        p.f.put(4, y, 0, p.f.facing("ladder", Side::front, "waterlogged=false"));
    }
    // A chute joins them.
    p.f.put(7, 9, 4, "polished_andesite");
    p.f.put(8, 9, 4, "polished_andesite");
    for (int y = 1; y < 9; ++y) {
        p.f.put(7, y, 2, "iron_bars");
    }
    p.f.put(7, 9, 3, "polished_andesite");
    p.f.put(7, 9, 2, "polished_andesite");
    p.work(FarmWork::feeding, 6, 1, 0, Side::back);
}

void build_grain_bins(Piecework& p) {
    const Mix steel = p.w.mix({{"light_gray_concrete", 5}, {"iron_block", 2}}), ring = p.w.mix({{"smooth_stone", 1}});
    raise_silo(p, 5, 5, 4, 8, steel, ring, true);
    raise_silo(p, 17, 5, 4, 8, steel, ring, true);
    // The elevator between them lifts the grain and drops it through two sloping pipes.
    for (int y = 1; y <= 17; ++y) {
        for (const auto& [u, v] : {std::pair{10, 4}, std::pair{12, 4}, std::pair{10, 6}, std::pair{12, 6}}) {
            p.f.put(u, y, v, "iron_bars");
        }
        p.f.put(11, y, 5, y % 5 == 0 ? "yellow_concrete" : "gray_concrete");
        if (y % 5 == 0) {
            for (int v = 4; v <= 6; ++v) {
                for (int u = 10; u <= 12; ++u) {
                    if (p.f.get(u, y, v) == air) {
                        p.f.put(u, y, v, "smooth_stone_slab[type=top]");
                    }
                }
            }
        }
    }
    p.f.put(11, 18, 5, "gray_concrete");
    for (int k = 1; k <= 5; ++k) {
        p.f.put(11 - k, 18 - k, 5, "gray_concrete");
        p.f.put(11 + k, 18 - k, 5, "gray_concrete");
        p.f.put(11 - k, 17 - k, 5, "gray_concrete");
        p.f.put(11 + k, 17 - k, 5, "gray_concrete");
    }
    // The pit where trailers tip out.
    for (int u = 9; u <= 13; ++u) {
        p.f.put(u, 0, 1, "iron_bars");
        p.f.put(u, -1, 1, "hay_block[axis=x]");
        p.f.put(u, 0, 0, "smooth_stone");
        p.f.put(u, 0, 2, "smooth_stone");
    }
    p.work(FarmWork::bagging_grain, 11, 1, 3, Side::front);
}

void build_kitchen_garden(Piecework& p) {
    const int w = p.width, d = p.depth, c = w / 2;
    const std::string fence = p.climate == Climate::dry ? "sandstone_wall" : "birch_fence";
    static constexpr std::array kBeds{"carrots[age=7]", "potatoes[age=7]", "beetroots[age=3]", "wheat[age=7]", "fern", "poppy"};
    const int shift = p.rng.pick(0, 5);
    for (int v = 0; v < d; ++v) {
        for (int u = 0; u < w; ++u) {
            const bool edge = u == 0 || v == 0 || u == w - 1 || v == d - 1;
            if (edge) {
                p.f.put(u, 0, v, "grass_block[snowy=false]");
                if (u != c) {
                    p.f.put(u, 1, v, fence);
                }
                if (v != 0) {
                    p.f.put(u, 1, v, fence);
                }
            } else if (u == c || v == 1 || v == d - 2) {
                p.f.put(u, 0, v, "packed_mud");
            } else if (p.climate == Climate::cold) {
                // No open water where it would freeze: berries and herbs instead.
                p.f.put(u, 0, v, "coarse_dirt");
                p.f.put(u, 1, v, v % 2 == 0 ? "sweet_berry_bush[age=3]" : "fern");
            } else if (std::abs(u - c) == 3 && v == d / 2) {
                p.f.put(u, 0, v, "water[level=0]");
                p.f.put(u, 1, v, p.stuff.wood + "_slab[type=bottom]");
            } else {
                p.f.put(u, 0, v, "farmland[moisture=7]");
                p.f.put(u, 1, v, kBeds[static_cast<std::size_t>(v + shift + (u > c ? 2 : 0)) % kBeds.size()]);
            }
        }
    }
    p.f.put(1, 1, d - 2, "composter[level=8]");
    p.f.put(w - 2, 1, d - 2, "beehive[facing=" + std::string(name_of(p.f.dir(Side::front))) + ",honey_level=0]");
    p.building("kitchen garden", c, 1, 1);
    p.work(FarmWork::gardening, c, 1, d / 2, Side::left);
    p.work(FarmWork::watering, c, 1, d / 2 + 1, Side::right);
}

void build_dung_heap(Piecework& p) {
    const Mix muck = p.w.mix({{"podzol[snowy=false]", 3}, {"packed_mud", 2}, {"coarse_dirt", 2}, {"brown_terracotta", 1}});
    const double cu = (p.width - 1) / 2.0, cv = p.depth / 2.0;
    for (int v = 0; v < p.depth; ++v) {
        for (int u = 0; u < p.width; ++u) {
            p.f.put(u, 0, v, "packed_mud");
            if (v == p.depth - 1 || ((u == 0 || u == p.width - 1) && v > 0)) {
                p.f.put(u, 1, v, p.stuff.base);
                p.f.put(u, 2, v, p.stuff.base_stairs == "sandstone_stairs" ? "sandstone_slab[type=bottom]" : "cobblestone_slab[type=bottom]");
            } else if (v > 0) {
                const int high = static_cast<int>(3.4 - std::hypot(u - cu, v - cv) * 0.95 + 0.5 * p.rng.unit());
                for (int k = 1; k <= high; ++k) {
                    p.f.put(u, k, v, muck);
                }
            }
        }
    }
    p.work(FarmWork::mucking_out, static_cast<int>(cu), 1, 0, Side::back);
}

void build_wood_store(Piecework& p) {
    const Walls b{1, 1, p.width - 2, p.depth - 2, 3, Shape::low, true};
    raise_shell(p, b);
    cut_opening(p, b, Side::front, b.u0 + 1, b.u1 - 1, 2);
    const std::string log = p.climate == Climate::dry ? "acacia_log" : p.climate == Climate::cold ? "spruce_log" : "oak_log";
    for (int u = b.u0 + 1; u < b.u1; ++u) {
        for (int k = 1; k <= p.rng.pick(1, 2); ++k) {
            p.f.put(u, k, b.v1 - 1, p.f.axis(log, Side::back));
        }
    }
    p.f.put(0, 1, 0, log + "[axis=y]");
    p.work(FarmWork::repairing, 2, 1, 0, Side::back);
}

void build_haystack(Piecework& p) {
    const double cu = (p.width - 1) / 2.0, cv = (p.depth - 1) / 2.0;
    constexpr int kTall = 6;
    for (int v = 0; v < p.depth; ++v) {
        for (int u = 0; u < p.width; ++u) {
            const double d = std::hypot(u - cu, v - cv);
            for (int k = 1; k <= kTall; ++k) {
                const double r = k <= 2 ? 3.1 : 3.1 - (k - 2) * 0.72;
                if (d <= r) {
                    p.f.put(u, k, v, "hay_block[axis=y]");
                }
            }
        }
    }
    const int u = static_cast<int>(cu), v = static_cast<int>(cv);
    int y = 1;
    while (p.f.get(u, y, v) != air) {
        ++y;
    }
    p.f.put(u, y, v, "spruce_fence");
    p.work(FarmWork::forking_hay, u, 1, 0, Side::back);
}

void build_piece(Piece piece, Piecework& p) {
    switch (piece) {
        using enum Piece;
        case great_barn: build_great_barn(p); break;
        case cow_shed: build_cow_shed(p); break;
        case dairy_hall: build_dairy_hall(p); break;
        case pig_sty: build_pig_sty(p); break;
        case coop: build_coop(p); break;
        case stable: build_stable(p); break;
        case sheep_fold: build_sheep_fold(p); break;
        case machine_shed: build_machine_shed(p); break;
        case silos: build_silos(p); break;
        case grain_bins: build_grain_bins(p); break;
        case kitchen_garden: build_kitchen_garden(p); break;
        case dung_heap: build_dung_heap(p); break;
        case wood_store: build_wood_store(p); break;
        case winery: build_winery(p); break;
        case press_barn: build_press_barn(p); break;
        case windmill: build_windmill(p); break;
        case glasshouse: build_glasshouse(p); break;
        case potting_shed: build_potting_shed(p); break;
        case nursery_beds: build_nursery_beds(p); break;
        case fish_pond: build_fish_pond(p); break;
        case smokehouse: build_smokehouse(p); break;
        case shop: build_shop(p); break;
        case market_hall: build_market_hall(p); break;
        case beehives: build_beehives(p); break;
        case haystack: build_haystack(p); break;
        case house:
        case courtyard_well: break;  // part of the yard itself
    }
}

// ---- The yard ----

class YardBuilder {
public:
    YardBuilder(World& world, const FarmPlot& plot, Farms& farms)
        : w_(world), plot_(plot), farms_(farms), yard_(lay_out_yard(plot.kind, plot.climate, plot.seed)), rng_(plot.seed ^ 0x9a4d),
          stuff_(stuff_for(world, plot.kind, plot.climate, plot.seed >> 3)), f_(frame_of(world.x0() + plot.box.x0, world.z0() + plot.box.z0, world.x0() + plot.box.x1, world.z0() + plot.box.z1, plot.front)) {}

    void build() {
        lay_ground();
        enclose();
        int v = kFrontMargin;
        for (const Placed& each : yard_.left) {
            put(each, kSideMargin, v, Side::right);
            v += each.width + kBetween;
        }
        v = kFrontMargin;
        for (const Placed& each : yard_.right) {
            put(each, yard_.width - 1 - kSideMargin, v, Side::left);
            v += each.width + kBetween;
        }
        int total = -kBetween;
        for (const Placed& each : yard_.back) {
            total += each.width + kBetween;
        }
        int u = (yard_.width - total) / 2;
        for (const Placed& each : yard_.back) {
            put(each, u, yard_.depth - 1 - kSideMargin, Side::front);
            u += each.width + kBetween;
        }
        furnish();
    }

private:
    Frame frame_of(int x0, int z0, int x1, int z1, Dir front) const {
        switch (front) {
            case Dir::south: return {w_, x0, plot_.y, z1, front};
            case Dir::north: return {w_, x1, plot_.y, z0, front};
            case Dir::east: return {w_, x1, plot_.y, z1, front};
            default: return {w_, x0, plot_.y, z0, front};
        }
    }

    // The open middle, in the plot's own coordinates.
    int open_left() const { return kSideMargin + yard_.left_depth + (yard_.left_depth > 0 ? 1 : 0); }
    int open_right() const { return yard_.width - 1 - kSideMargin - yard_.right_depth - (yard_.right_depth > 0 ? 1 : 0); }
    int open_back() const { return yard_.depth - 1 - kSideMargin - yard_.back_depth; }

    void lay_ground() {
        const bool dry = plot_.climate == Climate::dry;
        const Mix paving = plot_.kind == FarmKind::dairy   ? w_.mix({{"light_gray_concrete", 5}, {"smooth_stone", 2}, {"andesite", 1}})
                           : plot_.kind == FarmKind::hill  ? w_.mix({{"cobblestone", 3}, {"andesite", 2}, {"packed_mud", 2}, {"mossy_cobblestone", 1}})
                           : plot_.kind == FarmKind::winery || plot_.kind == FarmKind::farm_shop || plot_.kind == FarmKind::market ? w_.mix({{"andesite", 3}, {"cobblestone", 2}, {"gravel", 2}, {"stone", 1}})
                           : dry ? w_.mix({{"packed_mud", 4}, {"coarse_dirt", 2}, {"smooth_sandstone", 2}})
                                 : w_.mix({{"packed_mud", 4}, {"coarse_dirt", 4}, {"gravel", 2}, {"cobblestone", 1}});
        const Mix grass = dry ? w_.mix({{"coarse_dirt", 3}, {"grass_block[snowy=false]", 3}, {"rooted_dirt", 1}}) : w_.mix({{"grass_block[snowy=false]", 9}, {"coarse_dirt", 1}});
        const BlockId dirt = w_.id("dirt"), tuft = w_.id(dry ? "short_dry_grass" : plot_.climate == Climate::cold ? "fern" : "short_grass");
        const int gate = yard_.width / 2;
        for (int v = 0; v < yard_.depth; ++v) {
            for (int u = 0; u < yard_.width; ++u) {
                const double wobble = 1.6 * noise2(plot_.seed, u / 3.0, v / 3.0);
                const bool open = u >= open_left() - 1 && u <= open_right() + 1 && v >= 2 + wobble && v <= open_back() + 1;
                const bool drive = std::abs(u - gate) <= 2 && v <= open_back();
                f_.put(u, -1, v, dirt);
                f_.put(u, 0, v, open || drive ? paving : grass);
                if (!open && !drive && rng_.chance(0.2)) {
                    f_.put(u, 1, v, tuft);
                }
            }
        }
    }

    void enclose() {
        const int w = yard_.width, d = yard_.depth, gate = w / 2;
        const bool dry = plot_.climate == Climate::dry, stone = plot_.kind == FarmKind::hill || dry || plot_.kind == FarmKind::winery;
        const std::string fence = dry ? "sandstone_wall" : stone ? "cobblestone_wall" : plot_.climate == Climate::cold ? "spruce_fence" : plot_.kind == FarmKind::dairy ? "birch_fence" : "oak_fence";
        const bool hedge = !stone && plot_.climate == Climate::mild && rng_.chance(0.35);
        const bool open_front = plot_.kind == FarmKind::farm_shop || plot_.kind == FarmKind::market;
        for (int v = 0; v < d; ++v) {
            for (int u = 0; u < w; ++u) {
                if ((u != 0 && u != w - 1 && v != 0 && v != d - 1) || (v == 0 && (open_front || std::abs(u - gate) <= 2))) {
                    continue;
                }
                f_.put(u, 1, v, hedge ? "oak_leaves[persistent=true]" : fence);
                if (hedge) {
                    f_.put(u, 0, v, "grass_block[snowy=false]");
                }
            }
        }
        if (open_front) {
            return;
        }
        // Two pillars with lamps, and the gate standing open.
        const Mix pillar = stuff_.base;
        for (const int side : {-1, 1}) {
            const int u = gate + 3 * side;
            for (int y = 1; y <= 3; ++y) {
                f_.put(u, y, 0, pillar);
            }
            f_.put(u, 4, 0, "lantern[hanging=false]");
            for (const int v : {1, 2}) {
                f_.put(gate + 2 * side, 1, v, std::format("{}_fence_gate[facing={},in_wall=false,open=false,powered=false]", stuff_.wood, name_of(f_.dir(Side::right))));
            }
        }
    }

    // `edge` is the coordinate of its back wall for the columns and the row alike; `start` where it begins along the yard.
    void put(const Placed& placed, int edge_or_start, int start_or_edge, Side facing) {
        int u0, v0, u1, v1;
        if (facing == Side::right) {
            u0 = edge_or_start;
            u1 = u0 + placed.depth - 1;
            v0 = start_or_edge;
            v1 = v0 + placed.width - 1;
        } else if (facing == Side::left) {
            u1 = edge_or_start;
            u0 = u1 - placed.depth + 1;
            v0 = start_or_edge;
            v1 = v0 + placed.width - 1;
        } else {
            u0 = edge_or_start;
            u1 = u0 + placed.width - 1;
            v1 = start_or_edge;
            v0 = v1 - placed.depth + 1;
        }
        const int xa = f_.x(u0, v0), xb = f_.x(u1, v1), za = f_.z(u0, v0), zb = f_.z(u1, v1);
        const int x0 = std::min(xa, xb), x1 = std::max(xa, xb), z0 = std::min(za, zb), z1 = std::max(za, zb);
        const Dir front = f_.dir(facing);
        for (int v = v0; v <= v1; ++v) {
            for (int u = u0; u <= u1; ++u) {
                f_.put(u, 1, v, air);
            }
        }
        if (placed.piece == Piece::house) {
            const Lot lot{x0, z0, x1, z1, plot_.y, front, District::crafts};
            const Style style = farmhouse(w_, plot_.kind, plot_.climate, stuff_, rng_);
            build_house(w_, lot, style, Rng(rng_.bits()));
            note_house(x0, z0, x1, z1);
            return;
        }
        Piecework p{w_, farms_, frame_of(x0, z0, x1, z1, front), placed.width, placed.depth, plot_.climate, plot_.kind, stuff_, Rng(rng_.bits())};
        build_piece(placed.piece, p);
    }

    // Somewhere to stand on the ground floor, as near to the middle as possible.
    void note_house(int x0, int z0, int x1, int z1) {
        const int cx = (x0 + x1) / 2, cz = (z0 + z1) / 2, y = plot_.y;
        for (int ring = 0; ring < 5; ++ring) {
            for (int z = cz - ring; z <= cz + ring; ++z) {
                for (int x = cx - ring; x <= cx + ring; ++x) {
                    if (w_.get(x, y + 1, z) == air && w_.get(x, y + 2, z) == air && w_.get(x, y, z) != air) {
                        farms_.buildings.push_back({"farmhouse", {x, y + 1, z}});
                        farms_.work.push_back({FarmWork::cooking, {x, y + 1, z}, Dir::north});
                        return;
                    }
                }
            }
        }
    }

    // Well, kennel, cart, lamps and a tree; the drive from the gate and the ground before the buildings stay free.
    void furnish() {
        const int l = open_left() + 2, r = open_right() - 2, gate = yard_.width / 2, back = open_back();
        if (is_farmstead(plot_.kind)) {
            if (gate - 3 - l >= 3 && back > 14) {
                well(l + 1 + (gate - 3 - l - 3) / 2, back / 2 + 1);
            }
            if (r - gate >= 5) {
                kennel(r - 1, 5);
            }
        }
        if (r - gate >= 6 && back > 20 && plot_.climate != Climate::dry) {
            const int u = (gate + 3 + r) / 2, v = back / 2 + 3;
            for (int b = -1; b <= 1; ++b) {
                for (int a = -1; a <= 1; ++a) {
                    f_.put(u + a, 0, v + b, "grass_block[snowy=false]");
                    f_.put(u + a, 1, v + b, a == 0 && b == 0 ? air : w_.id(plot_.climate == Climate::cold ? "spruce_slab[type=bottom]" : "oak_slab[type=bottom]"));
                }
            }
            grow_tree(w_, f_.x(u, v), plot_.y + 1, f_.z(u, v), plot_.climate == Climate::cold ? Tree::spruce : rng_.chance(0.75) ? Tree::oak : Tree::cherry, Rng(rng_.bits()));
        }
        if (is_farmstead(plot_.kind) || plot_.kind == FarmKind::mill) {
            clutter(l, r, gate, back);
        }
        // Lamps at the corners of the open yard.
        for (const int v : {3, back - 1}) {
            for (const int u : {l - 1, r + 1}) {
                if (std::abs(u - gate) > 2 && f_.get(u, 1, v) == air && f_.get(u, 2, v) == air && f_.get(u, 0, v) != air) {
                    f_.put(u, 1, v, stuff_.wood + "_fence");
                    f_.put(u, 2, v, stuff_.wood + "_fence");
                    f_.put(u, 3, v, "lantern[hanging=false]");
                }
            }
        }
        if (plot_.kind == FarmKind::farm_shop || plot_.kind == FarmKind::market) {
            for (int u = 4; u + 2 < yard_.width; u += 5) {
                if (std::abs(u - gate) > 3) {
                    farms_.parking.push_back({u % 2 == 0 ? Parking::Of::car : Parking::Of::van, {f_.x(u, 3), plot_.y + 1, f_.z(u, 3)}, f_.dir(Side::back)});
                }
                for (int v = 1; v <= 5; ++v) {
                    f_.put(u + 2, 0, v, "white_concrete");
                }
            }
        }
    }

    // What gets left standing in a working yard, wherever there is still room.
    void clutter(int l, int r, int gate, int back) {
        const auto free = [&](int u0, int v0, int u1, int v1) {
            for (int v = v0 - 1; v <= v1 + 1; ++v) {
                for (int u = u0 - 1; u <= u1 + 1; ++u) {
                    if (std::abs(u - gate) <= 1 || f_.get(u, 1, v) != air || f_.get(u, 2, v) != air) {
                        return false;
                    }
                }
            }
            return true;
        };
        int carts = 0, piles = 0;
        for (int attempt = 0; attempt < 60; ++attempt) {
            const int u = rng_.pick(l, r - 1), v = rng_.pick(4, std::max(4, back - 5));
            if (carts == 0 && free(u, v, u + 2, v + 4)) {
                hay_cart(u, v);
                ++carts;
            } else if (piles < 5 && u + 1 <= r && free(u, v, u + 1, v + 1)) {
                static constexpr std::array kPiles{std::array{"barrel[facing=up,open=false]", "barrel[facing=up,open=false]", "composter[level=7]"},
                                                   std::array{"hay_block[axis=x]", "hay_block[axis=z]", "hay_block[axis=x]"},
                                                   std::array{"white_wool", "white_wool", "white_wool"},
                                                   std::array{"stripped_spruce_log[axis=x]", "stripped_spruce_log[axis=x]", "stripped_spruce_log[axis=x]"},
                                                   std::array{"composter[level=5]", "pumpkin", "barrel[facing=up,open=false]"}};
                const auto& pile = rng_.of(kPiles);
                f_.put(u, 1, v, pile[0]);
                f_.put(u + 1, 1, v, pile[1]);
                f_.put(u, 1, v + 1, "spruce_slab[type=bottom]");
                f_.put(u, 2, v, pile[2]);
                ++piles;
            }
        }
    }

    void hay_cart(int u, int v) {
        for (int b = 0; b < 4; ++b) {
            for (int a = 0; a < 3; ++a) {
                f_.put(u + a, 1, v + b, a == 1 ? stuff_.wood + "_slab[type=top]" : b % 3 == 0 ? f_.facing("grindstone", Side::front, "face=floor") : stuff_.wood + "_slab[type=top]");
                if (a == 1 || b % 3 != 0) {
                    f_.put(u + a, 2, v + b, "hay_block[axis=y]");
                }
            }
        }
        f_.put(u + 1, 3, v + 1, "hay_block[axis=x]");
        f_.put(u + 1, 3, v + 2, "hay_block[axis=x]");
        f_.put(u + 1, 1, v + 4, stuff_.wood + "_fence");  // the shaft
    }

    void well(int u, int v) {
        for (int b = -1; b <= 1; ++b) {
            for (int a = -1; a <= 1; ++a) {
                const bool middle = a == 0 && b == 0, corner = a != 0 && b != 0;
                if (middle) {
                    for (int k = -4; k <= 0; ++k) {
                        f_.put(u, k, v, k == -4 ? "stone_bricks" : plot_.climate == Climate::cold ? (k == 0 ? "smooth_stone" : "stone") : "water[level=0]");
                    }
                } else {
                    for (int k = -4; k <= 1; ++k) {
                        f_.put(u + a, k, v + b, stuff_.base);
                    }
                }
                if (corner && a == b) {
                    f_.put(u + a, 2, v + b, stuff_.wood + "_fence");
                    f_.put(u + a, 3, v + b, stuff_.wood + "_fence");
                }
                f_.put(u + a, 4, v + b, middle ? stuff_.wood + "_planks" : f_.facing(stuff_.wood + "_stairs", b < 0 ? Side::back : b > 0 ? Side::front : a < 0 ? Side::right : Side::left, "half=bottom"));
            }
        }
        f_.put(u, 3, v, "iron_chain[axis=y,waterlogged=false]");
        f_.put(u + 2, 1, v, "water_cauldron[level=3]");
        farms_.work.push_back({FarmWork::watering, {f_.x(u, v - 2), plot_.y + 1, f_.z(u, v - 2)}, f_.dir(Side::back)});
    }

    void kennel(int u, int v) {
        for (int b = 0; b <= 1; ++b) {
            f_.put(u, 1, v + b, b == 0 ? air : w_.id(stuff_.wood + "_planks"));
            f_.put(u - 1, 1, v + b, stuff_.wood + "_planks");
            f_.put(u + 1, 1, v + b, stuff_.wood + "_planks");
            f_.put(u - 1, 2, v + b, f_.facing(stuff_.roof_stairs, Side::right, "half=bottom"));
            f_.put(u + 1, 2, v + b, f_.facing(stuff_.roof_stairs, Side::left, "half=bottom"));
            f_.put(u, 2, v + b, stuff_.roof_slab + "[type=double]");
        }
        farms_.stalls.push_back({Beast::dog, {f_.x(u, v - 1), plot_.y + 1, f_.z(u, v - 1)}, f_.dir(Side::front)});
        farms_.stalls.push_back({Beast::cat, {f_.x(u + 1, v - 2), plot_.y + 1, f_.z(u + 1, v - 2)}, f_.dir(Side::left)});
    }

    World& w_;
    const FarmPlot& plot_;
    Farms& farms_;
    Yard yard_;
    Rng rng_;
    Stuff stuff_;
    Frame f_;
};

}  // namespace

Yard lay_out_yard(FarmKind kind, Climate climate, std::uint64_t seed) {
    using enum Piece;
    Rng rng(seed ^ 0x51);
    std::vector<Piece> left, right, back;
    int across = rng.pick(13, 17);  // the open middle
    const auto maybe = [&](double chance, Piece a, Piece b) { return rng.chance(chance) ? a : b; };
    switch (kind) {
        case FarmKind::smallholding:
            left = {house, kitchen_garden};
            right = {pig_sty, coop};
            back = {great_barn, maybe(0.5, haystack, dung_heap)};
            across = 13;
            break;
        case FarmKind::mixed:
            left = {house, stable, dung_heap};
            right = {maybe(0.5, machine_shed, cow_shed), maybe(0.5, pig_sty, coop)};
            back = {silos, great_barn, haystack};
            break;
        case FarmKind::dairy:
            left = {house, machine_shed};
            right = {dairy_hall, dung_heap};
            back = {silos, great_barn};
            across = 18;
            break;
        case FarmKind::grain:
            left = {house, machine_shed};
            right = {machine_shed, wood_store};
            back = {grain_bins, great_barn};
            across = 19;
            break;
        case FarmKind::hill:
            left = {house, maybe(0.5, kitchen_garden, wood_store)};
            right = {sheep_fold, stable};
            back = {great_barn};
            across = 13;
            break;
        case FarmKind::finca:
            left = {house, press_barn};
            right = {stable, coop};
            back = {great_barn, kitchen_garden};
            break;
        case FarmKind::northern:
            left = {house, wood_store, coop};
            right = {cow_shed, stable};
            back = {great_barn, smokehouse};
            break;
        case FarmKind::winery:
            left = {house};
            right = {press_barn};
            back = {winery};
            across = 15;
            break;
        case FarmKind::mill:
            left = {house};
            right = {wood_store};
            back = {windmill};
            across = 13;
            break;
        case FarmKind::glasshouse:
            left = {potting_shed};
            right = {beehives};
            back = {glasshouse, glasshouse, glasshouse};
            if (climate == Climate::cold) {
                right = {wood_store};
            }
            across = 17;
            break;
        case FarmKind::nursery:
            left = {potting_shed};
            right = {beehives};
            back = {nursery_beds, glasshouse};
            break;
        case FarmKind::fishery:
            left = {smokehouse};
            right = {wood_store};
            back = {fish_pond, fish_pond};
            across = 15;
            break;
        case FarmKind::farm_shop: back = {shop}; break;
        case FarmKind::market: back = {market_hall}; break;
    }
    Yard yard;
    // The house stays by the gate; the rest change places from farm to farm.
    if (left.size() > 2 && rng.chance(0.5)) {
        std::swap(left[1], left[2]);
    }
    if (right.size() > 1 && rng.chance(0.5)) {
        std::swap(right[0], right[1]);
    }
    if (back.size() > 1 && rng.chance(0.5)) {
        std::ranges::reverse(back);
    }
    const auto fill = [](const std::vector<Piece>& pieces, std::vector<Placed>& out, int& length, int& deep) {
        length = -kBetween;
        for (const Piece piece : pieces) {
            out.push_back(sized(piece));
            length += out.back().width + kBetween;
            deep = std::max(deep, out.back().depth);
        }
        length = std::max(length, 0);
    };
    int left_length = 0, right_length = 0, back_length = 0;
    fill(left, yard.left, left_length, yard.left_depth);
    fill(right, yard.right, right_length, yard.right_depth);
    fill(back, yard.back, back_length, yard.back_depth);
    const int middle = yard.left_depth + yard.right_depth > 0 ? yard.left_depth + across + yard.right_depth : 0;
    yard.width = std::max(middle, back_length) + 2 * kSideMargin + 1;
    const int columns = std::max(left_length, right_length);
    yard.depth = kFrontMargin + (columns > 0 ? columns + 4 : 9) + yard.back_depth + kSideMargin;
    return yard;
}

void build_yard(World& world, const FarmPlot& plot, Farms& farms) { YardBuilder(world, plot, farms).build(); }

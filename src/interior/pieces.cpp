#include "interior/pieces.hpp"

#include <algorithm>
#include <array>

namespace interior {

namespace {

// The cells in front of a piece, from where it is used.
std::vector<std::pair<int, int>> before(int wide, int b = 1) {
    std::vector<std::pair<int, int>> cells;
    for (int a = 0; a < wide; ++a) {
        cells.emplace_back(a, b);
    }
    return cells;
}

const char* pot(int kind) {
    static constexpr std::array<const char*, 10> kPots{"potted_fern", "potted_azalea_bush", "potted_bamboo", "potted_flowering_azalea_bush", "potted_white_tulip",
                                                       "potted_blue_orchid", "potted_cactus", "potted_allium", "potted_pink_tulip", "potted_oxeye_daisy"};
    return kPots[static_cast<std::size_t>(kind) % kPots.size()];
}

constexpr const char* kPane = "black_stained_glass_pane";
constexpr const char* kTap = "tripwire_hook[attached=false,facing=$o,powered=false]";
constexpr const char* kShelf = "$w_shelf[facing=$o,powered=false,side_chain=unconnected,waterlogged=false]";

}  // namespace

// ---- Living rooms ----

Piece sofa(int seats, bool table) {
    Piece p{.parts = {}, .wide = seats, .reach = before(seats)};
    for (int a = 0; a < seats; ++a) {
        p.parts.push_back({a, 0, 1, "$c_wool_stairs[facing=$i,half=bottom]"});
        p.parts.push_back({a, 1, 1, "$d_carpet", kSoft});
        p.parts.push_back({a, 2, 1, "$d_carpet", kSoft});
    }
    if (table) {
        p.parts.push_back({seats / 2, 2, 1, "$w_slab[type=bottom]"});
    }
    return p;
}

Piece corner_sofa(int seats, int side) {
    Piece p = sofa(seats, true);
    for (int b = 1; b <= side; ++b) {
        p.parts.push_back({0, b, 1, "$c_wool_stairs[facing=$l,half=bottom]"});
    }
    p.reach = {{1, 1}, {seats - 1, 1}};
    return p;
}

Piece television(int wide) {
    Piece p{.parts = {}, .wide = wide, .reach = {{wide / 2, 1}}};
    for (int a = 0; a < wide; ++a) {
        p.parts.push_back({a, 0, 1, "$v_slab[type=top]"});
        p.parts.push_back({a, 0, 2, wide > 3 && (a == 0 || a == wide - 1) ? "potted_fern" : kPane});
    }
    return p;
}

Piece screen_and_sofa(int seats, int away) {
    Piece p{.parts = {}, .wide = seats, .reach = before(seats, away - 1)};
    for (int a = 0; a < seats; ++a) {
        p.parts.push_back({a, 0, 1, "$v_slab[type=top]"});
        p.parts.push_back({a, 0, 2, seats > 3 && (a == 0 || a == seats - 1) ? "potted_fern" : kPane});
        p.parts.push_back({a, away, 1, "$c_wool_stairs[facing=$o,half=bottom]"});
        for (int b = 1; b < away; ++b) {
            p.parts.push_back({a, b, 1, "$d_carpet", kSoft});
        }
    }
    if (away >= 4) {
        p.parts.push_back({seats / 2, away - 2, 1, "$w_slab[type=bottom]"});
    }
    p.reach.emplace_back(seats / 2, 1);
    return p;
}

Piece armchair_and_lamp() {
    return {.parts = {{0, 0, 1, "$c_wool_stairs[facing=$i,half=bottom]"}, {1, 0, 1, "$w_slab[type=top]"}, {1, 0, 2, "$t", kSmall}}, .wide = 2, .reach = {{0, 1}}};
}

Piece bookcase(int wide, int high) {
    Piece p{.parts = {}, .wide = wide, .reach = {{0, 1}}};
    for (int a = 0; a < wide; ++a) {
        for (int h = 1; h <= high; ++h) {
            p.parts.push_back({a, 0, h, (a * 3 + h) % 5 == 4 ? "chiseled_bookshelf[facing=$o,slot_0_occupied=true,slot_1_occupied=true,slot_2_occupied=false,slot_3_occupied=true,slot_4_occupied=false,slot_5_occupied=true]"
                                                             : "bookshelf"});
        }
    }
    return p;
}

Piece low_shelf(int wide) {
    Piece p{.parts = {}, .wide = wide, .reach = {{0, 1}}};
    for (int a = 0; a < wide; ++a) {
        p.parts.push_back({a, 0, 1, a % 3 == 1 ? "bookshelf" : "$w_planks"});
        p.parts.push_back({a, 0, 2, a % 3 == 0 ? "$t" : a % 3 == 1 ? "potted_fern" : "decorated_pot[cracked=false,facing=$o]", kSmall | kMaybe});
    }
    return p;
}

Piece fireplace(bool lit) {
    return {.parts = {{0, 0, 1, "bricks"},
                      {0, 0, 2, "bricks"},
                      {2, 0, 1, "bricks"},
                      {2, 0, 2, "bricks"},
                      {1, 0, 1, lit ? "campfire[facing=$o,lit=true,signal_fire=false,waterlogged=false]" : "campfire[facing=$o,lit=false,signal_fire=false,waterlogged=false]"},
                      {0, 0, 3, "brick_stairs[facing=$i,half=bottom]"},
                      {1, 0, 3, "bricks"},
                      {2, 0, 3, "brick_stairs[facing=$i,half=bottom]"},
                      {1, 1, 1, "$d_carpet", kSoft},
                      {0, 1, 1, "$d_carpet", kSoft},
                      {2, 1, 1, "$d_carpet", kSoft}},
            .wide = 3,
            .reach = {{1, 1}}};
}

Piece upright_piano() {
    Piece p{.parts = {}, .wide = 3, .reach = {{0, 2}}};
    for (int a = 0; a < 3; ++a) {
        p.parts.push_back({a, 0, 1, "dark_oak_planks"});
        p.parts.push_back({a, 0, 2, a == 1 ? "dark_oak_slab[type=bottom]" : "dark_oak_planks"});
        p.parts.push_back({a, 1, 1, "smooth_quartz_slab[type=top]"});  // the keys
    }
    p.parts.push_back({1, 2, 1, "dark_oak_slab[type=bottom]"});
    return p;
}

Piece grand_piano() {
    Piece p{.parts = {}, .wide = 3, .reach = {{0, 4}, {2, 4}}};
    for (int b = 0; b < 3; ++b) {
        for (int a = 0; a < 3; ++a) {
            if (b > 0 || a < 2) {  // the curve of its side
                p.parts.push_back({a, b, 1, "polished_blackstone_slab[type=top]"});
            }
        }
    }
    p.parts.push_back({0, 0, 2, "black_concrete_slab[type=bottom]"});
    p.parts.push_back({0, 1, 2, "black_concrete_slab[type=bottom]"});
    for (int a = 0; a < 3; ++a) {
        p.parts.push_back({a, 3, 1, "smooth_quartz_slab[type=top]"});
    }
    p.parts.push_back({1, 4, 1, "black_wool_slab[type=bottom]"});
    return p;
}

Piece aquarium(int wide) {
    // Glass at both ends and in front, the wall behind; the board under it is as wide as the tank.
    Piece p{.parts = {}, .wide = wide, .reach = {{1, 2}}};
    for (int a = 0; a < wide; ++a) {
        const bool end = a == 0 || a == wide - 1;
        p.parts.push_back({a, 0, 1, "$v_planks"});
        p.parts.push_back({a, 0, 2, end ? "glass" : a % 2 == 1 ? "sea_pickle[pickles=3,waterlogged=true]" : "water[level=0]", end ? 0 : static_cast<int>(kBacked)});
        p.parts.push_back({a, 1, 1, "$v_planks"});
        p.parts.push_back({a, 1, 2, "glass"});
    }
    return p;
}

Piece floor_lamp(bool old) {
    if (old) {
        return {.parts = {{0, 0, 1, "$w_fence"}, {0, 0, 2, "lantern[hanging=false]", kSmall}}};
    }
    return {.parts = {{0, 0, 1, "iron_bars"}, {0, 0, 2, "pearlescent_froglight[axis=y]", kSmall}}};
}

Piece plant(int kind) { return {.parts = {{0, 0, 1, pot(kind), kSmall}}}; }

Piece big_plant() {
    return {.parts = {{0, 0, 1, "$v_planks"}, {0, 0, 2, "azalea_leaves[persistent=true]", kSmall}}};
}

Piece rug(int wide, int deep, bool border) {
    Piece p{.parts = {}, .wide = wide};
    for (int b = 0; b < deep; ++b) {
        for (int a = 0; a < wide; ++a) {
            const bool edge = a == 0 || b == 0 || a == wide - 1 || b == deep - 1;
            p.parts.push_back({a, b, 1, border && edge ? "$c_carpet" : "$d_carpet", kSoft});
        }
    }
    return p;
}

// ---- Eating and cooking ----

Piece dining_table(int length, bool dressed, bool old) {
    Piece p{.parts = {}, .wide = length};
    for (int a = 0; a < length; ++a) {
        p.parts.push_back({a, 0, 1, "$w_stairs[facing=$i,half=bottom]"});
        p.parts.push_back({a, 1, 1, "$v_slab[type=top]"});
        p.parts.push_back({a, 2, 1, "$w_stairs[facing=$o,half=bottom]"});
    }
    if (dressed) {
        p.parts.push_back({length / 2, 1, 2, old ? "candle[candles=3,lit=true,waterlogged=false]" : "potted_white_tulip", kMaybe});
        if (length > 3) {
            p.parts.push_back({0, 1, 2, "cake[bites=0]", kMaybe});
        }
    }
    return p;
}

Piece round_table(bool old) {
    return {.parts = {{0, 1, 1, "$w_stairs[facing=$l,half=bottom]"},
                      {1, 1, 1, "$v_fence"},
                      {1, 1, 2, old ? "$d_carpet" : "$v_pressure_plate[powered=false]"},
                      {2, 1, 1, "$w_stairs[facing=$r,half=bottom]"},
                      {1, 0, 1, "$w_stairs[facing=$i,half=bottom]", kMaybe},
                      {1, 2, 1, "$w_stairs[facing=$o,half=bottom]", kMaybe}},
            .wide = 3};
}

Piece small_table() {
    return {.parts = {{0, 0, 1, "$w_stairs[facing=$l,half=bottom]"}, {1, 0, 1, "$v_slab[type=top]"}, {1, 0, 2, "potted_oxeye_daisy", kSmall}, {2, 0, 1, "$w_stairs[facing=$r,half=bottom]"}},
            .wide = 3,
            .reach = {{0, 1}, {2, 1}}};
}

Piece kitchen_row(int length, bool old, bool rich) {
    Piece p{.parts = {}, .wide = length, .reach = before(length)};
    // The fridge stands at one end, the sink and the stove never side by side if there is room between them.
    const int fridge_at = old ? -1 : 0, sink = length >= 5 ? 2 : length - 2, stove = length - 1 - (length >= 6 ? 1 : 0);
    for (int a = 0; a < length; ++a) {
        if (a == fridge_at) {
            p.parts.push_back({a, 0, 1, "iron_block"});
            p.parts.push_back({a, 0, 2, "iron_block"});
            p.parts.push_back({a, 0, 3, "$k_stairs[facing=$i,half=top]", kMaybe});
        } else if (a == sink) {
            p.parts.push_back({a, 0, 1, "water_cauldron[level=3]"});
            p.parts.push_back({a, 0, 2, kTap, kMaybe | kBacked | kHigh});
        } else if (a == stove) {
            p.parts.push_back({a, 0, 1, old ? "smoker[facing=$o,lit=true]" : "smoker[facing=$o,lit=false]"});
            p.parts.push_back({a, 0, 3, old ? "$k_stairs[facing=$i,half=top]" : "polished_andesite_stairs[facing=$i,half=top]", kMaybe | kHigh | kBacked});
        } else {
            p.parts.push_back({a, 0, 1, "$k_stairs[facing=$i,half=top]"});
            const int thing = (a * 7 + length) % 5;
            if (thing < 3) {
                p.parts.push_back({a, 0, 2, thing == 0 ? "potted_fern" : thing == 1 ? "white_candle[candles=3,lit=false,waterlogged=false]" : "decorated_pot[cracked=false,facing=$o]", kMaybe | kSmall});
            }
            p.parts.push_back({a, 0, 3, kShelf, kMaybe | kHigh | kBacked});
        }
    }
    if (rich && length > 6) {
        p.parts.push_back({length - 1, 0, 2, "brewing_stand[has_bottle_0=false,has_bottle_1=false,has_bottle_2=false]", kMaybe | kSmall});  // the coffee machine
    }
    return p;
}

Piece kitchen_island(int length) {
    Piece p{.parts = {}, .wide = length};
    for (int a = 0; a < length; ++a) {
        p.parts.push_back({a, 0, 1, "$K"});
        p.parts.push_back({a, 1, 1, "$w_stairs[facing=$o,half=bottom]"});
    }
    p.parts.push_back({0, 0, 2, "potted_azalea_bush", kMaybe});
    for (int a = 0; a < length; ++a) {
        p.reach.emplace_back(a, -1);
    }
    return p;
}

Piece fridge() { return {.parts = {{0, 0, 1, "iron_block"}, {0, 0, 2, "iron_block"}}, .wide = 1, .reach = {{0, 1}}}; }

Piece hearth(int wide) {
    Piece p{.parts = {}, .wide = wide, .reach = {{wide / 2, 1}}};
    for (int a = 0; a < wide; ++a) {
        const bool end = a == 0 || a == wide - 1;
        p.parts.push_back({a, 0, 1, end ? "stone_bricks" : "campfire[facing=$o,lit=true,signal_fire=false,waterlogged=false]"});
        if (end) {
            p.parts.push_back({a, 0, 2, "stone_bricks"});
        }
        p.parts.push_back({a, 0, 3, "stone_brick_stairs[facing=$i,half=top]"});
    }
    return p;
}

// ---- Sleeping ----

Piece double_bed(bool tables, bool rich) {
    Piece p{.parts = {{1, 0, 1, "$c_bed[facing=$i,occupied=false,part=head]"},
                      {1, 1, 1, "$c_bed[facing=$i,occupied=false,part=foot]"},
                      {2, 0, 1, "$c_bed[facing=$i,occupied=false,part=head]"},
                      {2, 1, 1, "$c_bed[facing=$i,occupied=false,part=foot]"}},
            .wide = 4,
            .reach = {{0, 1}, {3, 1}},
            .reach_any = true};
    if (tables) {
        for (const int a : {0, 3}) {
            p.parts.push_back({a, 0, 1, "$v_slab[type=top]", kMaybe});
            p.parts.push_back({a, 0, 2, "$t", kMaybe | kSmall});
        }
    }
    for (int a = 0; a < 4; ++a) {
        p.parts.push_back({a, 1, 1, "$d_carpet", kSoft});
        p.parts.push_back({a, 2, 1, "$d_carpet", kSoft});
    }
    if (rich) {
        p.parts.push_back({1, 2, 1, "$v_slab[type=bottom]"});  // a bench at its foot
        p.parts.push_back({2, 2, 1, "$v_slab[type=bottom]"});
    }
    return p;
}

Piece single_bed(bool table) {
    Piece p{.parts = {{0, 0, 1, "$c_bed[facing=$i,occupied=false,part=head]"}, {0, 1, 1, "$c_bed[facing=$i,occupied=false,part=foot]"}, {1, 1, 1, "$d_carpet", kSoft}, {1, 2, 1, "$d_carpet", kSoft}},
            .wide = table ? 2 : 1,
            .reach = {{1, 1}}};
    if (table) {
        p.parts.push_back({1, 0, 1, "$v_slab[type=top]"});
        p.parts.push_back({1, 0, 2, "$t", kSmall});
    }
    return p;
}

Piece bunk_bed() {
    Piece p = single_bed(false);
    p.parts.push_back({0, 0, 2, "$d_bed[facing=$i,occupied=false,part=head]"});
    p.parts.push_back({0, 1, 2, "$d_bed[facing=$i,occupied=false,part=foot]"});
    return p;
}

Piece cot() {
    return {.parts = {{0, 0, 1, "white_wool_slab[type=bottom]"}, {1, 0, 1, "$c_wool_slab[type=bottom]"}, {0, 1, 1, "$w_trapdoor[facing=$o,half=bottom,open=true]"}, {1, 1, 1, "$w_trapdoor[facing=$o,half=bottom,open=true]"}},
            .wide = 2,
            .reach = {{0, 2}}};
}

Piece wardrobe(int wide) {
    Piece p{.parts = {}, .wide = wide, .reach = before(wide)};
    for (int a = 0; a < wide; ++a) {
        for (const int h : {1, 2}) {
            p.parts.push_back({a, 0, h, "$w_trapdoor[facing=$i,half=bottom,open=true]"});  // doors at the front of a shallow cupboard
        }
        p.parts.push_back({a, 0, 3, "$w_slab[type=bottom]"});
    }
    return p;
}

Piece chest_of_drawers(int wide) {
    Piece p{.parts = {}, .wide = wide, .reach = before(wide)};
    for (int a = 0; a < wide; ++a) {
        p.parts.push_back({a, 0, 1, "barrel[facing=$o,open=false]"});
        p.parts.push_back({a, 0, 2, a == 0 ? "$t" : "potted_pink_tulip", kMaybe | kSmall});
    }
    return p;
}

Piece toys(int kind) {
    static constexpr std::array<const char*, 6> kLow{"yellow_wool", "red_shulker_box[facing=up]", "lime_wool_slab[type=bottom]", "light_blue_shulker_box[facing=up]", "orange_concrete_slab[type=bottom]", "note_block"};
    static constexpr std::array<const char*, 4> kHighest{"red_wool_slab[type=bottom]", "blue_wool_slab[type=bottom]", "pink_wool_slab[type=bottom]", "lime_candle[candles=2,lit=false,waterlogged=false]"};
    const auto at = static_cast<std::size_t>(kind);
    return {.parts = {{0, 0, 1, kLow[at % kLow.size()]}, {1, 0, 1, kLow[(at + 1) % kLow.size()]}, {at % 2 == 0 ? 0 : 1, 0, 2, kHighest[at % kHighest.size()], kMaybe | kSmall}}, .wide = 2, .reach = {{0, 1}}};
}

// ---- Washing ----

Piece shower(bool rich) {
    // The corner itself stays free to stand in, behind a glass screen.
    return {.parts = {{0, 0, 1, "light_gray_carpet", kSoft},
                      {0, 0, 3, rich ? "iron_trapdoor[facing=$o,half=top,open=false,powered=false]" : kTap, rich ? static_cast<int>(kHigh) : kHigh | kBacked},
                      {1, 0, 1, "light_blue_stained_glass_pane", kSmall},
                      {1, 0, 2, "light_blue_stained_glass_pane", kSmall}},
            .wide = 2,
            .reach = {{0, 0}, {0, 1}}};
}

Piece bathtub() {
    return {.parts = {{0, 0, 1, "smooth_quartz_stairs[facing=$l,half=bottom]"}, {1, 0, 1, "smooth_quartz_stairs[facing=$r,half=bottom]"}, {0, 0, 2, kTap, kMaybe | kBacked | kHigh}, {0, 1, 1, "$d_carpet", kSoft}},
            .wide = 2,
            .reach = {{0, 1}, {1, 1}}};
}

Piece toilet() {
    return {.parts = {{0, 0, 1, "quartz_stairs[facing=$i,half=bottom]"}, {0, 0, 2, "stone_button[face=wall,facing=$o,powered=false]", kMaybe | kBacked | kHigh}}, .wide = 1, .reach = {{0, 1}}};
}

Piece basin(int wide, bool rich) {
    Piece p{.parts = {}, .wide = wide, .reach = {{0, 1}}};
    for (int a = 0; a < wide; ++a) {
        const bool bowl = a == 0 || (rich && a == wide - 1);
        p.parts.push_back({a, 0, 1, bowl ? "water_cauldron[level=3]" : "$k_stairs[facing=$i,half=top]"});
        p.parts.push_back({a, 0, 2, "iron_trapdoor[facing=$o,half=bottom,open=true,powered=false]", kMaybe | kBacked | kHigh});  // the mirror
    }
    return p;
}

Piece washing_machine() {
    return {.parts = {{0, 0, 1, "dispenser[facing=$o,triggered=false]"}, {0, 0, 2, "white_carpet"}}, .wide = 1, .reach = {{0, 1}}};
}

Piece towels() { return {.parts = {{0, 0, 2, "$c_wall_banner[facing=$o]", kBacked | kHigh}}}; }

Piece coats(int wide) {
    Piece p{.parts = {}, .wide = wide, .reach = {{0, 1}}};
    for (int a = 0; a < wide; ++a) {
        p.parts.push_back({a, 0, 1, "$w_slab[type=bottom]"});  // a bench for shoes
        p.parts.push_back({a, 0, 3, kShelf, kMaybe | kBacked | kHigh});
    }
    return p;
}

// ---- Work ----

Piece desk(int wide, bool screen) {
    Piece p{.parts = {}, .wide = wide, .reach = {{wide > 1 ? 1 : 0, wide > 1 ? 1 : 2}}};
    for (int a = 0; a < wide; ++a) {
        p.parts.push_back({a, 0, 1, "$w_slab[type=top]"});
    }
    p.parts.push_back({0, 0, 2, screen ? kPane : "$t", kSmall});
    if (wide > 1) {
        p.parts.push_back({wide - 1, 0, 2, screen ? "$t" : "potted_cactus", kSmall});
    }
    p.parts.push_back({0, 1, 1, "$v_stairs[facing=$o,half=bottom]"});
    return p;
}

Piece desk_block(int pairs) {
    Piece p{.parts = {}, .wide = pairs};
    for (int a = 0; a < pairs; ++a) {
        p.parts.push_back({a, 0, 1, "$c_wool_stairs[facing=$i,half=bottom]"});
        p.parts.push_back({a, 1, 1, "$w_slab[type=top]"});
        p.parts.push_back({a, 2, 1, "$w_slab[type=top]"});
        p.parts.push_back({a, 3, 1, "$c_wool_stairs[facing=$o,half=bottom]"});
        p.parts.push_back({a, 1, 2, a % 3 == 2 ? "potted_fern" : kPane});
        p.parts.push_back({a, 2, 2, a % 4 == 3 ? "white_candle[candles=2,lit=false,waterlogged=false]" : kPane});
    }
    return p;
}

Piece meeting_table(int length, bool two_wide) {
    Piece p{.parts = {}, .wide = length};
    const int last = two_wide ? 3 : 2;
    for (int a = 0; a < length; ++a) {
        p.parts.push_back({a, 0, 1, "$c_wool_stairs[facing=$i,half=bottom]"});
        for (int b = 1; b < last; ++b) {
            p.parts.push_back({a, b, 1, "$v_slab[type=top]"});
        }
        p.parts.push_back({a, last, 1, "$c_wool_stairs[facing=$o,half=bottom]"});
    }
    p.parts.push_back({length / 2, 1, 2, "potted_white_tulip"});
    return p;
}

Piece wall_screen(int wide) {
    Piece p{.parts = {}, .wide = wide};
    for (int a = 0; a < wide; ++a) {
        p.parts.push_back({a, 0, 1, "$v_slab[type=top]"});
        p.parts.push_back({a, 0, 2, kPane});
        p.parts.push_back({a, 0, 3, kPane});
    }
    return p;
}

Piece boss_desk() {
    // It stands free, the chair behind it towards the wall, two visitors in front.
    return {.parts = {{1, 0, 1, "black_wool_stairs[facing=$i,half=bottom]"},
                      {0, 1, 1, "$v_slab[type=top]"},
                      {1, 1, 1, "$v_slab[type=top]"},
                      {2, 1, 1, "$v_slab[type=top]"},
                      {1, 1, 2, kPane},
                      {2, 1, 2, "$t"},
                      {0, 3, 1, "$w_stairs[facing=$o,half=bottom]"},
                      {2, 3, 1, "$w_stairs[facing=$o,half=bottom]"}},
            .wide = 3,
            .reach = {{0, 0}, {2, 0}},
            .reach_any = true};
}

Piece server_rack(int wide) {
    static constexpr std::array<const char*, 3> kFronts{"polished_blackstone", "iron_block", "black_concrete"};
    Piece p{.parts = {}, .wide = wide, .reach = before(wide)};
    for (int a = 0; a < wide; ++a) {
        for (int h = 1; h <= 3; ++h) {
            p.parts.push_back({a, 0, h, (a + h) % 4 == 0 ? "verdant_froglight[axis=y]" : kFronts[static_cast<std::size_t>(a * 3 + h) % 3]});
        }
    }
    return p;
}

Piece reception_desk(int wide) {
    Piece p{.parts = {}, .wide = wide, .reach = {{0, 0}}};
    for (int a = 0; a < wide; ++a) {
        p.parts.push_back({a, 2, 1, a == 0 || a == wide - 1 ? "$K" : "$k_stairs[facing=$i,half=top]"});
    }
    p.parts.push_back({wide / 2, 1, 1, "$c_wool_stairs[facing=$i,half=bottom]"});
    p.parts.push_back({wide / 2 - 1, 2, 2, kPane, kMaybe});
    p.parts.push_back({wide - 1, 2, 2, "potted_white_tulip", kMaybe});
    return p;
}

Piece copier() { return {.parts = {{0, 0, 1, "white_concrete"}, {0, 0, 2, "light_gray_concrete_slab[type=bottom]", kSmall}, {1, 0, 1, "dropper[facing=$o,triggered=false]"}}, .wide = 2, .reach = {{0, 1}, {1, 1}}}; }

Piece water_cooler() { return {.parts = {{0, 0, 1, "white_concrete"}, {0, 0, 2, "light_blue_stained_glass", kSmall}}, .wide = 1, .reach = {{0, 1}}}; }

Piece pigeonholes(int wide) {
    Piece p{.parts = {}, .wide = wide, .reach = {{0, 1}}};
    for (int a = 0; a < wide; ++a) {
        for (const int h : {1, 2}) {
            p.parts.push_back({a, 0, h, (a + h) % 3 == 0 ? "$w_planks" : "barrel[facing=$o,open=false]"});
        }
    }
    return p;
}

// ---- Keeping fit ----

Piece treadmill() {
    return {.parts = {{0, 0, 1, "iron_bars"}, {0, 0, 2, kPane, kSmall}, {0, 1, 1, "black_concrete_slab[type=bottom]"}, {0, 2, 1, "black_concrete_slab[type=bottom]"}}, .wide = 1, .reach = {{0, 3}}};
}
Piece weights() {
    return {.parts = {{0, 0, 1, "anvil[facing=$l]"}, {1, 0, 1, "$v_slab[type=bottom]"}, {2, 0, 1, "anvil[facing=$l]"}, {1, 1, 1, "black_carpet", kSoft}}, .wide = 3, .reach = {{1, 1}}};
}
Piece punchbag(int tall) {
    Piece p{.parts = {{0, 0, 2, "red_wool"}}, .wide = 1};
    for (int h = 3; h <= tall; ++h) {
        p.parts.push_back({0, 0, h, "iron_chain[axis=y]"});
    }
    return p;
}
Piece mat() {
    Piece p{.parts = {}, .wide = 2};
    for (int b = 0; b < 3; ++b) {
        p.parts.push_back({0, b, 1, "blue_carpet", kSoft});
        p.parts.push_back({1, b, 1, "light_blue_carpet", kSoft});
    }
    return p;
}

// ---- Old trades and stores ----

Piece barrels(int wide, int high) {
    Piece p{.parts = {}, .wide = wide, .reach = {{0, 1}}};
    for (int a = 0; a < wide; ++a) {
        p.parts.push_back({a, 0, 1, a % 2 == 0 ? "barrel[facing=$o,open=false]" : "barrel[facing=up,open=false]"});
        if (high > 1) {
            p.parts.push_back({a, 0, 2, a % 3 == 1 ? "lantern[hanging=false]" : "barrel[facing=$o,open=false]", kMaybe});
        }
    }
    return p;
}

Piece crates(int wide, int kind) {
    static constexpr std::array<const char*, 6> kGoods{"hay_block[axis=y]", "stripped_spruce_log[axis=$a]", "composter[level=7]", "$c_wool", "barrel[facing=up,open=false]", "$w_planks"};
    Piece p{.parts = {}, .wide = wide, .reach = {{0, 1}}};
    for (int a = 0; a < wide; ++a) {
        const auto n = static_cast<std::size_t>(kind + a);
        p.parts.push_back({a, 0, 1, kGoods[n % kGoods.size()]});
        if (n % 3 != 1) {
            p.parts.push_back({a, 0, 2, kGoods[(n + 1) % 2 == 0 ? 0 : 5], kMaybe});
        }
    }
    return p;
}

Piece forge() {
    return {.parts = {{0, 0, 1, "blast_furnace[facing=$o,lit=true]"},
                      {1, 0, 1, "stone_bricks"},
                      {1, 0, 2, "campfire[facing=$o,lit=true,signal_fire=false,waterlogged=false]", kSmall},
                      {2, 0, 1, "blast_furnace[facing=$o,lit=false]"},
                      {0, 0, 2, "stone_bricks"},
                      {2, 0, 2, "stone_bricks"},
                      {0, 0, 3, "stone_brick_stairs[facing=$l,half=top]", kMaybe},
                      {2, 0, 3, "stone_brick_stairs[facing=$r,half=top]", kMaybe}},
            .wide = 3,
            .reach = before(3)};
}

Piece anvil_stand() { return {.parts = {{0, 1, 1, "anvil[facing=$l]"}, {2, 1, 1, "water_cauldron[level=2]"}}, .wide = 3}; }

Piece work_bench(int wide, int trade) {
    static constexpr std::array<std::array<const char*, 4>, 5> kBenches{{
        {"smithing_table", "grindstone[face=floor,facing=$o]", "crafting_table", "chest[facing=$o,type=single,waterlogged=false]"},             // smith
        {"crafting_table", "stonecutter[facing=$o]", "$w_planks", "stripped_oak_log[axis=$a]"},                                                  // carpenter
        {"loom[facing=$o]", "$c_wool", "$d_wool", "chest[facing=$o,type=single,waterlogged=false]"},                                             // weaver
        {"decorated_pot[cracked=false,facing=$o]", "packed_mud", "terracotta", "decorated_pot[cracked=false,facing=$o]"},                        // potter
        {"cartography_table", "fletching_table", "brown_wool", "crafting_table"}                                                                // cobbler
    }};
    Piece p{.parts = {}, .wide = wide, .reach = before(wide)};
    const auto& bench = kBenches[static_cast<std::size_t>(trade) % kBenches.size()];
    for (int a = 0; a < wide; ++a) {
        p.parts.push_back({a, 0, 1, bench[static_cast<std::size_t>(a) % bench.size()]});
        p.parts.push_back({a, 0, 3, kShelf, kMaybe | kBacked | kHigh});
    }
    return p;
}

Piece loom_and_wool() { return {.parts = {{0, 0, 1, "loom[facing=$o]"}, {1, 0, 1, "$c_wool"}, {1, 0, 2, "$d_wool_slab[type=bottom]", kMaybe | kSmall}}, .wide = 2, .reach = {{0, 1}}}; }

Piece oven() {
    Piece p{.parts = {}, .wide = 3, .reach = before(3)};
    for (int a = 0; a < 3; ++a) {
        p.parts.push_back({a, 0, 1, a == 1 ? "smoker[facing=$o,lit=true]" : "bricks"});
        p.parts.push_back({a, 0, 2, "bricks"});
        p.parts.push_back({a, 0, 3, a == 1 ? "bricks" : "brick_stairs[facing=$i,half=bottom]", kMaybe});
    }
    return p;
}

namespace {
const char* ware(int trade, int n) {
    static constexpr std::array<std::array<const char*, 4>, 6> kWares{{
        {"cake[bites=0]", "hay_block[axis=y]", "candle[candles=2,lit=false,waterlogged=false]", "cake[bites=2]"},     // bread
        {"$c_wool", "$d_wool", "white_wool", "$c_wool_slab[type=bottom]"},                                             // cloth
        {"decorated_pot[cracked=false,facing=$o]", "flower_pot", "decorated_pot[cracked=false,facing=$o]", "potted_fern"},  // pots
        {"brewing_stand[has_bottle_0=true,has_bottle_1=true,has_bottle_2=false]", "potted_red_mushroom", "potted_allium", "amethyst_cluster[facing=up,waterlogged=false]"},  // cures
        {"melon", "pumpkin", "composter[level=7]", "hay_block[axis=y]"},                                               // greens
        {"lantern[hanging=false]", "bell[attachment=floor,facing=$o,powered=false]", "waxed_copper_bulb[lit=false,powered=false]", "chiseled_bookshelf[facing=$o]"}   // odds and ends
    }};
    return kWares[static_cast<std::size_t>(trade) % kWares.size()][static_cast<std::size_t>(n) % 4];
}
}  // namespace

Piece counter_with_goods(int wide, int trade) {
    // Runs across the room; whoever sells stands behind it, towards the wall.
    Piece p{.parts = {}, .wide = wide, .reach = {{0, 0}}};
    for (int a = 0; a < wide; ++a) {
        p.parts.push_back({a, 1, 1, a % 2 == 0 ? "$w_planks" : "barrel[facing=$i,open=false]"});
        if (a % 2 == 1) {
            p.parts.push_back({a, 1, 2, ware(trade, a / 2), kMaybe});
        }
    }
    return p;
}

Piece shelf_of(int wide, int trade) {
    Piece p{.parts = {}, .wide = wide, .reach = {{0, 1}}};
    for (int a = 0; a < wide; ++a) {
        p.parts.push_back({a, 0, 1, a % 3 == 0 ? "barrel[facing=$o,open=false]" : "$w_planks"});
        p.parts.push_back({a, 0, 2, ware(trade, a), kMaybe | kSmall});
        p.parts.push_back({a, 0, 3, kShelf, kMaybe | kBacked | kHigh});
    }
    return p;
}

Piece brewing_table() {
    return {.parts = {{0, 0, 1, "$v_planks"}, {0, 0, 2, "brewing_stand[has_bottle_0=true,has_bottle_1=false,has_bottle_2=true]", kSmall}, {1, 0, 1, "water_cauldron[level=3]"}, {2, 0, 1, "$v_planks"}, {2, 0, 2, "potted_warped_fungus", kSmall}},
            .wide = 3,
            .reach = before(3)};
}

Piece firewood(int wide) {
    Piece p{.parts = {}, .wide = wide};
    for (int a = 0; a < wide; ++a) {
        const bool deep = a % 2 == 0;
        p.parts.push_back({a, 0, 1, deep ? "oak_log[axis=$a]" : "spruce_log[axis=$a]"});
        if (deep) {
            p.parts.push_back({a, 0, 2, "stripped_oak_log[axis=$a]", kMaybe});
        }
    }
    return p;
}

Piece tavern_table() {
    return {.parts = {{0, 0, 1, "$w_stairs[facing=$i,half=bottom]"}, {1, 0, 1, "$w_stairs[facing=$i,half=bottom]"}, {0, 1, 1, "$v_slab[type=top]"}, {1, 1, 1, "$v_slab[type=top]"},
                      {0, 1, 2, "candle[candles=2,lit=true,waterlogged=false]"}, {0, 2, 1, "$w_stairs[facing=$o,half=bottom]"}, {1, 2, 1, "$w_stairs[facing=$o,half=bottom]"}},
            .wide = 2};
}

Piece tool_wall(int wide) {
    Piece p{.parts = {}, .wide = wide, .reach = before(wide)};
    static constexpr std::array<const char*, 4> kBench{"smithing_table", "crafting_table", "red_shulker_box[facing=up]", "chest[facing=$o,type=single,waterlogged=false]"};
    for (int a = 0; a < wide; ++a) {
        p.parts.push_back({a, 0, 1, kBench[static_cast<std::size_t>(a) % kBench.size()]});
        p.parts.push_back({a, 0, 2, a % 2 == 0 ? kTap : "lever[face=wall,facing=$o,powered=false]", kMaybe | kBacked | kHigh});
        p.parts.push_back({a, 0, 3, kShelf, kMaybe | kBacked | kHigh});
    }
    return p;
}

}  // namespace interior

// Fronts by rule: rows of windows between piers, with what their age and height would have. Every window lies back in the wall, and behind its glass is one room of many.
#pragma once

#include <cstdint>
#include <span>
#include <string_view>

#include "engine/tools/smooth_street/solid.hpp"

namespace street {

struct FrontStyle {
    Stuff wall = Stuff::front_cream, trim = Stuff::front_cream, between = Stuff::front_cream;  // `between`: the wall from one row of windows to the next
    Stuff glass = Stuff::window, frame = Stuff::white_paint;
    float storey = 3.8F, bay = 3, wide = 1.4F, tall = 2, sill = 0.9F;  // `wide` and `tall`: of a window; `sill`: how high over the floor it begins
    float deep = 0.28F;       // the glass behind the piers
    float proud = 0;          // the piers before the wall between the rows
    int columns = 2, rows = 2;  // of panes, where one is near enough to count them
    bool sills = false, strings = false, pilasters = false, hoods = false;
    int arched = -1;          // which row from above has round arches; -1: none
    float cornice = 0.6F;     // how high it is, and nearly as far out; 0: none
    float shops = 4.3F;       // how high the ground floor is
    bool awning = true;
};

// Part of a wall: `front` at the lower left of its lowest row, `bays` wide and `count` rows high. The rows are `how.storey` high. `rich`: with frames, sills and the like.
struct Rows {
    float wide = 0;
    int bays = 1, count = 1, arched = -1;  // counted from below
    bool rich = false;
    std::uint32_t seed = 0;
};
void windows(Solid& to, const Front& front, const Rows& rows, const FrontStyle& how);

// A shop: a low wall, glass, and behind it a room with its goods. `front` stands on the footpath at its left end.
struct Shop {
    float wide = 6, high = 4.3F;
    float awning = 0;        // how far it stands out over the footpath; 0: none
    std::string_view name;   // on its board, in capitals; empty: a plain board
    std::uint32_t seed = 0;
};
void shop_front(Solid& to, const Front& front, const Shop& shop, const FrontStyle& how);

// How a house is likely to look, from its height and its number; and for those next to the landmarks from photographs.
FrontStyle style_of(std::int64_t structure, double high);

}  // namespace street

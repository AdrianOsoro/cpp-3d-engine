// Old shops and warehouses of the inner city: two to six floors, a verandah of iron lace, and rooms on every floor.
#pragma once

#include <cstdint>
#include <string>

#include "melbourne/town.hpp"
#include "metro/rooms.hpp"

namespace melbourne {

enum class Front : std::uint8_t {
    italianate,  // stucco, round-headed windows, a heavy cornice with urns
    warehouse,   // brick, great arches through several floors
    deco,        // smooth piers that run up past the roof
    plain        // brick with painted sills, much altered
};
struct ShopLook {
    Front front;
    Mix wall;
    std::string trim;       // block and stairs family
    std::string trim_block;
    std::string glass;
    std::string roof;       // of the verandah
    std::string lace;       // under the verandah's edge
};
ShopLook shop_look(const Town& t, std::uint64_t pick);

struct Shophouse {
    int floors;
    int shops;              // side by side at the street
    metro::RoomKind first;  // what the leftmost sells
    bool verandah = true;
    bool homes = false;     // flats above, or offices
};
// Fills the plot; its stairs stand at the back. Needs a width of at least 11 and a depth of at least 11.
void build_shophouse(const metro::Kit& kit, const Shophouse& plan, const ShopLook& look, std::uint64_t seed);

}  // namespace melbourne

// Shops that stand on a lot of their own, for suburbs, country towns and roadsides. Any generator can place them: it gives a
// level, empty rectangle whose front lies along a street or footpath, and everything is built inside that rectangle.
#pragma once

#include <cstdint>
#include <string_view>

#include "metro/kit.hpp"
#include "shops/centre.hpp"

namespace shops {

enum class LotKind : std::uint8_t {
    supermarket,     // Coles, Woolworths or ALDI behind its own car park
    hardware,        // Bunnings with a nursery and a sausage sizzle
    office_goods,    // Officeworks
    bottle_shop,     // Dan Murphy's
    chemist,         // Chemist Warehouse
    servo,           // fuel, with a shop
    drive_through,   // McDonald's, KFC or Hungry Jack's
    strip,           // a row of shops under one verandah, with the names from the street in mind
    cafes,           // tables on the footpath, for a street with trams
    fish_and_chips, milk_bar, op_shop,
    pub,             // two storeys, with a beer garden
    club             // the RSL, with its flagpole and garden
};
inline constexpr int kLotKinds = 14;

// The least a lot must measure: along the street, and away from it. Larger ones are filled too.
struct LotSize {
    int width, depth;
};
LotSize size_of(LotKind kind);

// `name` picks the shop where a kind has several; empty lets the seed choose. `ground` is the height of the lot's top block.
void build_lot(World& world, const metro::Plot& lot, int ground, LotKind kind, std::uint64_t seed, std::string_view name = "", Report* report = nullptr);

}  // namespace shops

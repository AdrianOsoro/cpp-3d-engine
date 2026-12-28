// Shelves, fruit stands and the other pieces that all kinds of shops share.
#include <algorithm>
#include <array>
#include <format>
#include <string>

#include "shops/fittings.hpp"

namespace shops {

void Shop::till(std::string_view what, int work_u, int work_v, int queue_u, int queue_v) const {
    room.spot(std::format("work: {}{}{}", brand.name, what.empty() ? "" : " ", what), work_u, 0, work_v);
    room.spot(std::format("queue: {}{}{}", brand.name, what.empty() ? "" : " ", what), queue_u, 0, queue_v);
}

std::string carpet_like(std::string_view block) { return std::string(block.substr(0, block.rfind('_'))) + "_carpet"; }

void hang_ceiling(const Kit& kit, int u0, int v0, int u1, int v1, int h, std::string_view panel, int every) {
    kit.box(u0, h, v0, u1, h, v1, panel);
    const BlockId light = kit.id("sea_lantern");
    for (int v = v0 + 2; v <= v1; v += every) {
        for (int u = u0 + 2; u < u1; u += every) {
            // Long lamps, two blocks at a time.
            kit.put(u, h, v, light);
            kit.put(u + 1, h, v, light);
        }
    }
}

std::string_view packets(std::uint64_t seed, int kind, int along, int h) {
    using Goods = std::array<std::string_view, 6>;
    static constexpr std::array<Goods, 16> kGoods{
        Goods{"orange_terracotta", "yellow_terracotta", "brown_wool", "honeycomb_block", "barrel[facing=up,open=false]", "yellow_wool"},     // bread and spreads
        Goods{"orange_wool", "yellow_wool", "red_wool", "yellow_concrete", "blue_wool", "orange_concrete"},                                  // breakfast
        Goods{"red_concrete", "red_wool", "lime_terracotta", "yellow_concrete", "light_gray_wool", "orange_concrete"},                       // tins and pasta
        Goods{"red_concrete", "blue_concrete", "lime_concrete", "orange_concrete", "black_concrete", "light_blue_concrete"},                 // drinks
        Goods{"purple_wool", "blue_wool", "yellow_concrete", "magenta_wool", "red_wool", "lime_wool"},                                       // crisps and lollies
        Goods{"cyan_wool", "light_blue_wool", "blue_wool", "white_wool", "lime_concrete", "light_blue_concrete"},                            // cleaning
        Goods{"white_wool", "white_concrete", "light_blue_wool", "pink_wool", "white_wool", "light_gray_wool"},                              // paper
        Goods{"brown_wool", "green_wool", "pink_wool", "orange_terracotta", "light_blue_wool", "brown_terracotta"},                          // pets and babies
        Goods{"bookshelf", "bookshelf", "bookshelf", "bookshelf", "bookshelf", "bookshelf"},                                                 // books
        Goods{"purple_terracotta", "red_terracotta", "green_terracotta", "black_terracotta", "green_wool", "barrel[facing=up,open=false]"},  // wine
        Goods{"white_concrete", "light_blue_concrete", "red_concrete", "yellow_concrete", "white_wool", "pink_concrete"},                    // medicine
        Goods{"iron_block", "gray_concrete", "red_concrete", "barrel[facing=up,open=false]", "yellow_concrete", "light_gray_concrete"},      // tools
        Goods{"white_concrete", "light_blue_concrete", "yellow_wool", "white_wool", "white_concrete", "pink_wool"},                          // dairy
        Goods{"red_terracotta", "pink_terracotta", "red_wool", "pink_wool", "pink_terracotta", "red_nether_bricks"},                         // meat
        Goods{"blue_wool", "light_blue_wool", "white_wool", "packed_ice", "light_blue_concrete", "red_wool"},                                // frozen
        Goods{"light_gray_wool", "blue_wool", "white_wool", "pink_wool", "brown_wool", "gray_wool"}};                                        // clothes
    const Goods& goods = kGoods[static_cast<std::size_t>(kind) % kGoods.size()];
    return goods[hash_at(seed, kind, h, (along + h) / 2) % goods.size()];
}

void shelf_run(const Kit& kit, int u, int v0, int v1, int high, int kind, std::uint64_t seed) {
    for (int v = v0; v <= v1; ++v) {
        for (int h = 1; h <= high; ++h) {
            kit.put(u, h, v, packets(seed + static_cast<std::uint64_t>(u), kind, v, h));
        }
    }
}

void trolleys(const Kit& kit, int u0, int v, int count, Side along) {
    for (int i = 0; i < count; ++i) {
        kit.furnish(u0 + du(along) * i, 1, v + dv(along) * i, "cauldron");
    }
}

void fruit_stand(const Kit& kit, int u0, int v, int u1, std::uint64_t seed, Side face) {
    static constexpr std::array kFruit{"red_wool", "orange_wool", "yellow_wool", "lime_wool", "green_wool", "purple_wool", "brown_wool", "lime_concrete", "orange_concrete", "white_wool"};
    const int low = face == Side::front ? v : v + 1, high = face == Side::front ? v + 1 : v;
    for (int u = u0; u <= u1; ++u) {
        const std::string fruit = kFruit[hash_at(seed, u / 2, 0, v) % kFruit.size()], above = kFruit[hash_at(seed, u / 2, 1, v) % kFruit.size()];
        kit.put(u, 1, low, kit.stairs(fruit, across(face)));
        kit.put(u, 1, high, "barrel[facing=up,open=false]");
        kit.put(u, 2, high, kit.stairs(above, across(face)));
    }
}

void sofa_group(const Kit& kit, int u, int v, int h, std::string_view colour) {
    const std::string wool = std::string(colour) + "_wool";
    for (int i = 0; i < 3; ++i) {
        kit.furnish(u + i, h + 1, v, kit.stairs(wool, Side::front));
        kit.furnish(u + i, h + 1, v + 3, kit.stairs(wool, Side::back));
    }
    kit.furnish(u + 1, h + 1, v + 1, "dark_oak_slab[type=top]");
}

void planter(const Kit& kit, int u0, int v0, int u1, int v1, int h, std::string_view rim, std::uint64_t seed) {
    static constexpr std::array kPlants{"fern", "flowering_azalea", "azalea", "fern", "azalea_leaves[persistent=true]", "white_tulip", "lily_of_the_valley"};
    const bool narrow = u1 - u0 < 2 || v1 - v0 < 2;
    for (int v = v0; v <= v1; ++v) {
        for (int u = u0; u <= u1; ++u) {
            if (!narrow && (u == u0 || u == u1 || v == v0 || v == v1)) {
                kit.put(u, h + 1, v, rim);
            } else {
                kit.put(u, h + 1, v, "moss_block");
                kit.put(u, h + 2, v, kPlants[hash_at(seed, u, h, v) % kPlants.size()]);
            }
        }
    }
}

}  // namespace shops

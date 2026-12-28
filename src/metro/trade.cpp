// Shopping, travel and work: shopping centre, car park, supermarket, fuel station, hotel, station, building site and works.
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "metro/places.hpp"
#include "metro/rooms.hpp"

namespace metro {

namespace {

// Letters on a dark board that stands on the front edge of a roof.
void board(const Kit& kit, int middle, int h, int v, std::string_view words, std::string_view paint, std::string_view ground = "black_concrete") {
    const int half = Kit::text_width(words) / 2 + 2;
    kit.box(middle - half, h, v, middle + half, h + 6, v, ground);
    kit.text(middle - Kit::text_width(words) / 2, h + 1, v - 1, words, paint);
}

void paint_bays(const Kit& kit, int u0, int u1, int v, int h) {
    for (int u = u0; u <= u1; u += 4) {
        kit.box(u, h, v, u, h, v + 4, "white_concrete");
    }
}

}  // namespace

void build_mall(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth(), cu = width / 2;
    kit.box(0, 0, 0, width - 1, 0, depth - 1, looks.pavement);
    constexpr int kRise = kDeck, kFloors = 3, kTop = kRise * kFloors;
    constexpr int kVoid = 5, kGallery = 3;  // half of the open middle, and the walks beside it
    const int u0 = 2, u1 = width - 3, v0 = 3, v1 = depth - 2;
    Shell shell = looks.civic[(seed + 1) % looks.civic.size()];
    shell.bay = 6;
    shell.floor = "polished_diorite";
    for (int floor = 0; floor < kFloors; ++floor) {
        storey(kit, u0, v0, u1, v1, floor * kRise, kRise, shell);
    }
    flat_roof(kit, u0, v0, u1, v1, kTop, shell);

    // Coloured fins break up the long side walls, and a tall glass front marks the way in.
    const std::array<std::string_view, 4> fins = looks.character == Character::glass       ? std::array<std::string_view, 4>{"blue_concrete", "light_blue_concrete", "cyan_concrete", "white_concrete"}
                                                 : looks.character == Character::brick     ? std::array<std::string_view, 4>{"red_terracotta", "orange_terracotta", "brown_terracotta", "yellow_terracotta"}
                                                 : looks.character == Character::sandstone ? std::array<std::string_view, 4>{"cyan_terracotta", "light_blue_terracotta", "white_terracotta", "orange_terracotta"}
                                                                                          : std::array<std::string_view, 4>{"lime_terracotta", "green_terracotta", "stripped_oak_wood[axis=y]", "moss_block"};
    for (int v = v0 + 3; v < v1 - 1; v += 3) {
        const std::string_view paint = fins[hash_at(seed, 0, 0, v) % fins.size()];
        const int low = 6 + static_cast<int>(hash_at(seed, 0, 1, v) % 3), high = kTop - static_cast<int>(hash_at(seed, 0, 2, v) % 4);
        for (const int u : {u0 - 1, u1 + 1}) {
            for (int h = low; h <= high; ++h) {
                if (kit.empty(u, h, v)) {
                    kit.put(u, h, v, paint);
                }
            }
        }
    }
    for (int u = cu - 8; u <= cu + 8; ++u) {
        for (int h = 1; h < kTop; ++h) {
            const bool beam = std::abs(u - cu) % 4 == 0 || h % kRise == 0;
            kit.put(u, h, v0 - 1, air);
            kit.put(u, h, v0, beam ? "white_concrete" : "light_blue_stained_glass");
        }
    }
    kit.box(cu - 9, 1, v0 - 2, cu - 9, kTop + 2, v0, "white_concrete");
    kit.box(cu + 9, 1, v0 - 2, cu + 9, kTop + 2, v0, "white_concrete");
    kit.box(cu - 9, kTop, v0 - 2, cu + 9, kTop + 2, v0, "white_concrete");
    board(kit, cu, kTop + 3, v0 - 1, "MALL", "yellow_concrete", fins[0]);
    for (const int door : {-6, -2, 2, 6}) {
        kit.clear(cu + door - 1, 1, v0, cu + door + 1, 3, v0);
        kit.door(cu + door - (door < 0 ? 0 : 1), 1, v0, Side::back, shell.wood);
        kit.put(cu + door - (door < 0 ? 1 : 0), 1, v0, "glass_pane");
        kit.put(cu + door - (door < 0 ? 1 : 0), 2, v0, "glass_pane");
        kit.put(cu + door + 1, 1, v0, "glass_pane");
        kit.put(cu + door + 1, 2, v0, "glass_pane");
        kit.box(cu + door - 1, 3, v0, cu + door + 1, 3, v0, "glass");
    }

    // The open middle, from the ground to a glass roof.
    const int vm = (v0 + v1) / 2, void0 = vm - 8, void1 = vm + 7;
    for (int floor = 1; floor <= kFloors; ++floor) {
        const int h = floor * kRise;
        kit.clear(cu - kVoid, h, void0, cu + kVoid, h, void1);
        if (floor == kFloors) {
            continue;
        }
        kit.box(cu - kVoid, h, vm - 1, cu + kVoid, h, vm + 1, shell.floor);  // the bridge
        for (int v = void0; v <= void1; ++v) {
            if (std::abs(v - vm) > 1) {
                kit.put(cu - kVoid - 1, h + 1, v, "glass_pane");
                kit.put(cu + kVoid + 1, h + 1, v, "glass_pane");
            }
        }
        for (int u = cu - kVoid; u <= cu + kVoid; ++u) {
            kit.put(u, h + 1, void0 - 1, "glass_pane");
            kit.put(u, h + 1, void1 + 1, "glass_pane");
            for (const int v : {vm - 1, vm + 1}) {
                kit.put(u, h + 1, v, "glass_pane");
            }
        }
    }
    for (int v = void0 - 1; v <= void1 + 1; ++v) {
        for (int u = -kVoid - 1; u <= kVoid + 1; ++u) {
            const int rise = (kVoid + 1 - std::abs(u) + 1) / 2;
            const bool beam = (v - void0 + 1) % 4 == 0 || std::abs(u) == kVoid + 1 || u == 0;
            kit.put(cu + u, kTop + 1 + rise, v, beam ? "white_concrete" : "light_blue_stained_glass");
            if (v == void0 - 1 || v == void1 + 1 || std::abs(u) == kVoid + 1) {
                kit.box(cu + u, kTop + 1, v, cu + u, kTop + rise, v, "white_concrete");
            }
        }
    }
    // Stairs side by side: ground to the first bridge, and from there to the top gallery.
    for (const int side : {-1, 1}) {
        const int u = side < 0 ? cu - 4 : cu + 2;
        kit.flight(u, 0, vm - 1 - kRise, Side::back, kRise, 3, "polished_deepslate", false);
        kit.flight(u, kRise, vm + 2, Side::back, kRise, 3, "polished_deepslate", false);
        for (int w = 0; w < 3; ++w) {
            kit.put(u + w, kRise + 1, vm - 1, air);
            kit.put(u + w, kRise + 1, vm + 1, air);
            kit.put(u + w, 2 * kRise + 1, void1 + 1, air);
        }
    }
    // Trees, seats and a pool on the ground floor.
    for (int v = -2; v <= 2; ++v) {
        for (int u = -2; u <= 2; ++u) {
            const bool edge = std::max(std::abs(u), std::abs(v)) == 2;
            kit.put(cu + u, 1, void1 - 2 + v, edge ? "smooth_quartz" : "water[level=0]");
        }
    }
    kit.put(cu, 1, void1 - 2, "sea_lantern");
    for (const int side : {-1, 1}) {
        kit.put(cu + side * 3, 1, void0 - 4, "grass_block[snowy=false]");
        kit.put(cu + side * 3, 2, void0 - 4, "flowering_azalea");
        kit.furnish(cu + side * 4, 1, void0 - 4, kit.stairs("birch", side < 0 ? Side::right : Side::left));
    }

    // Shops on both sides of every floor, each with a glass front, a sign and its own trade.
    const int wall_left = cu - kVoid - kGallery - 1, wall_right = cu + kVoid + kGallery + 1, back_wall = void1 + kGallery + 1;
    const int units = std::max(2, (back_wall - v0) / 9);
    int number = static_cast<int>(seed % 7);
    const auto front_of = [&](int u, int v, int h, bool open, std::string_view colour) {
        for (int k = 1; k < kRise; ++k) {
            kit.put(u, h + k, v, k == kRise - 1 ? kit.id(std::string(colour) + "_concrete") : open && k <= 3 ? air : kit.id("glass"));
        }
    };
    for (int floor = 0; floor < kFloors; ++floor) {
        const int h = floor * kRise;
        for (const bool left : {true, false}) {
            const int wall = left ? wall_left : wall_right, a = left ? u0 + 1 : wall_right + 1, b = left ? wall_left - 1 : u1 - 1;
            for (int n = 0; n < units; ++n) {
                const int s0 = v0 + 1 + n * (back_wall - v0) / units, s1 = v0 + (n + 1) * (back_wall - v0) / units - 1;
                const RoomKind kind = kShops[static_cast<std::size_t>(number++) % std::size(kShops)];
                const int door = (s0 + s1) / 2;
                for (int v = s0; v <= s1; ++v) {
                    front_of(wall, v, h, std::abs(v - door) <= 1, colour_of(kind));
                }
                kit.box(a, h + 1, s1 + 1, left ? wall : b, h + kRise - 1, s1 + 1, shell.inner);
                if (!left) {
                    kit.box(wall, h + 1, s1 + 1, wall, h + kRise - 1, s1 + 1, shell.inner);
                }
                const Kit room = kit.raised(h).part(a, s0, b, s1, left ? 3 : 1);
                fit_room(room, kind, left ? door - s0 : s1 - door, hash_at(seed, a, h, s0));
                kit.spot("mall shop", left ? wall - 1 : wall + 1, h, door);
            }
        }
        // Behind: stairs to the roof on the left, one large shop on the right, a way through between them.
        const int large = cu + 5;
        kit.box(u0 + 1, h + 1, back_wall, u1 - 1, h + kRise - 1, back_wall, shell.inner);
        kit.clear(wall_left + 1, h + 1, back_wall, large - 1, h + 4, back_wall);
        kit.box(large, h + 1, back_wall + 1, large, h + kRise - 1, v1 - 1, shell.inner);
        if (floor == kFloors - 1) {
            kit.clear(large, h + 1, back_wall, u1 - 1, h + 4, back_wall);
            kit.clear(large, h + 1, back_wall + 1, large, h + kRise - 1, v1 - 1);
        } else {
            for (int u = large + 1; u < u1; ++u) {
                front_of(u, back_wall, h, u >= large + 2 && u <= large + 4, floor == 0 ? "green" : "red");
            }
        }
        const Kit big = kit.raised(h).part(large + 1, back_wall + 1, u1 - 1, v1 - 1);
        fit_room(big, floor == 0 ? RoomKind::grocer : floor == 1 ? RoomKind::clothes : RoomKind::cafe, 2, hash_at(seed, 9, h, 0));
        kit.spot(floor == kFloors - 1 ? "mall food court" : "mall department store", large + 3, h, back_wall + 1);
        for (int v = v0 + 3; v < void0 - 2; v += 4) {
            kit.furnish(cu - 5, h + 1, v, "potted_azalea_bush");
            kit.furnish(cu + 5, h + 1, v, "potted_azalea_bush");
        }
        ceiling_lights(kit, u0, v0, u1, v1, h + kRise, 4);
    }
    // The food court carries on along the top gallery at the front.
    const Kit terrace = kit.raised(2 * kRise).part(cu - 7, v0 + 1, cu + 7, void0 - 2, 2);
    fit_room(terrace, RoomKind::cafe, 7, seed);
    kit.stairwell(u0 + 1, 0, v1 - 5, std::array{kRise, kRise, kRise}, kit.id("light_gray_concrete"), "polished_andesite", true);
    kit.spot("mall stairs", u0 + 2, 0, v1 - 6);
    kit.spot("mall top gallery", cu - 7, 2 * kRise, vm);
    kit.spot("mall first gallery", cu - 7, kRise, vm);

    roof_plant(kit, u0, v0 + 3, u1, v1, kTop, seed);

    // Out at the back: doors below, and the footbridge to the car park above the street.
    kit.clear(cu - 1, 1, v1, cu + 1, 3, v1 + 1);
    kit.door(cu, 1, v1, Side::front, shell.wood);
    kit.put(cu - 1, 1, v1, "glass");
    kit.put(cu - 1, 2, v1, "glass");
    kit.put(cu + 1, 1, v1, "glass");
    kit.put(cu + 1, 2, v1, "glass");
    kit.box(cu - 1, 3, v1, cu + 1, 3, v1, "glass");
    constexpr int kStreet = 2 * kKerb + 1;
    for (int v = v1; v <= depth + kStreet + 1; ++v) {
        for (int u = cu - 2; u <= cu + 2; ++u) {
            const bool side = std::abs(u - cu) == 2;
            kit.put(u, kRise, v, side ? "white_concrete" : "polished_andesite");
            for (int h = 1; h <= 3; ++h) {
                kit.put(u, kRise + h, v, side ? (v % 4 == 0 ? "white_concrete" : "light_blue_stained_glass") : "air");
            }
            kit.put(u, kRise + 4, v, side || v % 4 != 0 ? "white_concrete" : "sea_lantern");
        }
    }
    kit.spot("mall footbridge", cu, kRise, depth + 5);
}

void build_car_park(const Kit& kit, const CityLooks& looks, std::uint64_t) {
    const int width = kit.width(), depth = kit.depth(), cu = width / 2;
    kit.box(0, 0, 0, width - 1, 0, depth - 1, looks.pavement);
    const int u0 = 1, u1 = width - 2, v0 = 1, v1 = depth - 2;
    const Mix deck = kit.world().mix({{"light_gray_concrete", 9}, {"smooth_stone", 1}});
    const BlockId rail = kit.id("smooth_stone"), white = kit.id("white_concrete");
    static constexpr std::array kPaint{"lime_concrete", "orange_concrete", "light_blue_concrete"};
    for (int level = 0; level < kDecks; ++level) {
        const int h = level * kDeck;
        kit.box(u0, h, v0, u1, h, v1, level == 0 ? looks.asphalt : deck);
        if (level > 0) {
            kit.ring(u0, h, v0, u1, h, v1, white);
            kit.ring(u0, h + 1, v0, u1, h + 1, v1, rail);
            for (int u = u0; u <= u1; ++u) {
                // Coloured louvres in front of the parapets tell the levels apart.
                kit.put(u, h, 0, u % 3 == 0 ? kPaint[static_cast<std::size_t>(level)] : "white_concrete");
                kit.put(u, h + 1, 0, u % 3 == 0 ? kPaint[static_cast<std::size_t>(level)] : "light_gray_concrete");
                kit.put(u, h, depth - 1, u % 3 == 0 ? kPaint[static_cast<std::size_t>(level)] : "white_concrete");
            }
        }
        for (const int v : {3, 15, 20, depth - 8}) {
            paint_bays(kit, 2, width - 10, v, h);
        }
        // Columns stand on the lines between bays.
        if (level + 1 < kDecks) {
            for (int u = 2; u <= width - 10; u += 8) {
                for (const int v : {2, 19, 20, depth - 4}) {
                    kit.box(u, h + 1, v, u, h + kDeck - 1, v, white);
                }
            }
            for (const int v : {v0, v1}) {
                kit.box(u1, h + 1, v, u1, h + kDeck - 1, v, white);
            }
        }
        for (int u = 6; u < width - 11; u += 8) {
            for (const int v : {11, 29}) {
                if (level + 1 < kDecks) {
                    kit.put(u, h + kDeck, v, "sea_lantern");
                }
                kit.put(u, h, v, "white_concrete");  // arrows along the aisles
                kit.put(u + 1, h, v, "white_concrete");
            }
        }
    }
    for (int u = 6; u < width - 11; u += 8) {
        for (const int v : {11, 29}) {
            for (int level = 1; level < kDecks; ++level) {
                kit.put(u, level * kDeck, v, "sea_lantern");
            }
        }
    }
    // Two ramps, one above the other's end: up towards the back, then up towards the front.
    const auto ramp = [&](int u, int v, int dir, int h) {
        for (int i = 0; i < 2 * kDeck; ++i) {
            for (int w = 0; w < 3; ++w) {
                const int cv = v + dir * i, at = h + 1 + i / 2;
                kit.clear(u + w, at, cv, u + w, at + 4, cv);
                if (i >= 3) {
                    kit.put(u + w, h + kDeck, cv, air);
                }
                kit.put(u + w, at, cv, i % 2 == 0 ? "smooth_stone_slab[type=bottom]" : "smooth_stone");
                if (h == 0) {
                    kit.box(u + w, 1, cv, u + w, std::max(1, at - 1), cv, at > 1 ? kit.id("smooth_stone") : kit.id(i % 2 == 0 ? "smooth_stone_slab[type=bottom]" : "smooth_stone"));
                }
            }
        }
        for (int i = 3; i < 2 * kDeck; ++i) {
            for (const int side : {u - 1, u + 3}) {
                if (kit.empty(side, h + kDeck + 1, v + dir * i)) {
                    kit.put(side, h + kDeck + 1, v + dir * i, "iron_bars");
                }
            }
        }
    };
    ramp(width - 9, 12, 1, 0);
    ramp(width - 5, 27, -1, kDeck);
    // In from the street, stairs in the back corner, and the footbridge's landing on the first deck.
    drive_in(kit, looks, width - 9, width - 4);
    kit.box(width - 9, 0, 0, width - 4, 0, 1, looks.asphalt);
    kit.stairwell(width - 11, 0, depth - 7, std::array{kDeck, kDeck}, white, "polished_andesite", true);
    kit.clear(cu - 1, kDeck + 1, 0, cu + 1, kDeck + 3, 1);
    kit.box(cu - 2, kDeck, 0, cu + 2, kDeck, 1, "polished_andesite");
    board(kit, 10, 2 * kDeck + 2, 0, "CAR", "white_concrete", "blue_concrete");
    for (int level = 0; level < kDecks; ++level) {
        kit.spot("car park deck", 8, level * kDeck, 11);
    }
}

void build_supermarket(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth(), middle = width / 2;
    kit.box(0, 0, 0, width - 1, 0, depth - 1, looks.pavement);
    kit.box(1, 0, 0, width - 2, 0, 19, looks.asphalt);
    drive_in(kit, looks, middle - 4, middle + 4);
    paint_bays(kit, 2, width - 2, 1, 0);
    paint_bays(kit, 2, width - 2, 13, 0);
    kit.box(middle - 4, 0, 1, middle + 4, 0, 5, looks.asphalt);
    // Trolleys wait under a shelter; islands with trees split the rows.
    for (const int u : {8, width - 10}) {
        kit.box(u, 1, 18, u + 3, 1, 19, "iron_bars");
        for (const int a : {u - 1, u + 4}) {
            kit.box(a, 1, 19, a, 3, 19, "iron_block");
        }
        kit.box(u - 1, 4, 18, u + 4, 4, 20, "light_blue_stained_glass");
    }
    for (const int u : {1, width - 2}) {
        kit.box(u, 0, 7, u, 0, 11, "grass_block[snowy=false]");
        kit.tree(u, 9, Tree::birch, hash_at(seed, u, 0, 0));
    }
    static constexpr std::array kBrands{"green", "red", "blue", "orange"};
    const std::string brand = kBrands[seed % kBrands.size()];
    Shell shell = looks.civic[(seed + 2) % looks.civic.size()];
    shell.bay = 6;
    shell.floor = "smooth_quartz";
    constexpr int kHigh = 7;
    const int u0 = 2, u1 = width - 3, v0 = kMarketFront, v1 = depth - 2;
    storey(kit, u0, v0, u1, v1, 0, kHigh, shell);
    flat_roof(kit, u0, v0, u1, v1, kHigh, shell);
    // A glass front under a canopy in the shop's own colour.
    for (int u = u0 + 1; u < u1; ++u) {
        for (int h = 1; h <= 4; ++h) {
            kit.put(u, h, v0, u % 5 == 0 ? "white_concrete" : "glass");
            kit.put(u, h, v0 - 1, air);
        }
        kit.put(u, 5, v0 - 1, air);
        for (int v = v0 - 3; v < v0; ++v) {
            kit.put(u, 5, v, v == v0 - 3 ? brand + "_concrete" : u % 6 == 0 && v == v0 - 2 ? "sea_lantern" : "white_concrete");
        }
        if (u % 9 == 3) {
            kit.box(u, 1, v0 - 3, u, 4, v0 - 3, "iron_bars");
        }
    }
    for (const int door : {middle - 6, middle + 6}) {
        kit.clear(door, 1, v0, door + 1, 2, v0);
        kit.door(door, 1, v0, Side::back, shell.wood);
        kit.door(door + 1, 1, v0, Side::back, shell.wood, true);
        kit.spot("supermarket door", door, 0, v0 + 1);
    }
    board(kit, middle, kHigh + 1, v0 - 1, "MARKET", "white_concrete", brand + "_concrete");
    // Tills across the front, shelves behind them, cold cabinets along the back.
    for (int u = u0 + 3; u < u1 - 3; u += 4) {
        if (std::abs(u - middle + 6) > 1 && std::abs(u - middle - 6) > 1) {
            kit.box(u, 1, v0 + 3, u, 1, v0 + 5, brand + "_concrete");
            kit.put(u, 2, v0 + 5, "black_stained_glass_pane");
        }
    }
    static constexpr std::array kGoods{"melon", "pumpkin", "barrel[facing=up]", "hay_block[axis=y]", "red_wool", "yellow_wool", "dried_kelp_block", "honeycomb_block", "white_wool", "brown_mushroom_block"};
    for (int u = u0 + 3; u < u1 - 2; u += 3) {
        for (int v = v0 + 8; v < v1 - 5; ++v) {
            for (int h = 1; h <= 2; ++h) {
                kit.put(u, h, v, kGoods[hash_at(seed, u, h, v / 3) % kGoods.size()]);
            }
            kit.put(u, 3, v, v % 4 == 0 ? brand + "_carpet" : "white_carpet");
        }
    }
    const int store = v1 - 4;
    kit.box(u0 + 1, 1, store, u1 - 1, kHigh - 1, store, shell.inner);
    for (int u = u0 + 1; u < u1; ++u) {
        if (u != middle) {
            kit.put(u, 1, store - 1, "packed_ice");
            kit.put(u, 2, store - 1, "light_blue_stained_glass_pane");
        }
        if (u % 3 != 0) {
            kit.furnish(u, 1, v1 - 1, "barrel[facing=up]");
            kit.furnish(u, 2, v1 - 1, "barrel[facing=up]");
        }
    }
    kit.door(middle, 1, store, Side::back, "spruce");
    kit.spot("supermarket store room", middle, 0, store + 1);
    for (const int u : {u0 + 6, u1 - 8}) {
        air_conditioning(kit, u, kHigh, v1 - 7);
    }
    roof_plant(kit, u0, v0, u1, v1, kHigh, seed);
    kit.spot("supermarket aisle", middle, 0, v0 + 7);
}

void build_fuel_station(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth(), cu = width / 2;
    static constexpr std::array kBrands{"red", "green", "blue", "orange"};
    const std::string brand = kBrands[seed % kBrands.size()], paint = brand + "_concrete";
    kit.box(0, 0, 0, width - 1, 0, depth - 1, looks.asphalt);
    drive_in(kit, looks, 3, 11);
    drive_in(kit, looks, width - 12, width - 4);
    // Grass and flowers between the two ways in.
    kit.box(13, 0, 0, width - 14, 0, 2, "grass_block[snowy=false]");
    for (int u = 13; u < width - 13; ++u) {
        kit.put(u, 1, 0, "azalea_leaves[persistent=true]");
        kit.put(u, 1, 1, u % 3 == 0 ? "red_tulip" : "white_tulip");
    }
    // The canopy, with its colour round the edge and lights beneath.
    const int c0 = 7, c1 = 19, half = 14;
    for (int v = c0; v <= c1; ++v) {
        for (int u = cu - half; u <= cu + half; ++u) {
            const bool edge = v == c0 || v == c1 || std::abs(u - cu) == half;
            kit.put(u, 6, v, edge ? "white_concrete" : (u - cu + 30) % 3 == 0 && v % 3 == 1 ? "sea_lantern" : "white_concrete");
            kit.put(u, 7, v, edge ? paint : "smooth_stone_slab[type=bottom]");
        }
    }
    for (const int island : {cu - 9, cu, cu + 9}) {
        kit.box(island - 1, 0, 9, island + 1, 0, 17, "smooth_stone");
        kit.ring(island - 1, 0, 9, island + 1, 0, 17, "yellow_concrete");
        for (const int v : {9, 17}) {
            kit.box(island, 1, v, island, 5, v, "iron_block");
        }
        for (const int v : {11, 15}) {
            kit.put(island, 1, v, "white_concrete");
            kit.put(island, 2, v, "black_concrete");
            kit.put(island, 3, v, paint + "_slab[type=bottom]");
            for (const Side s : {Side::left, Side::right}) {
                kit.put(island + du(s), 2, v, kit.facing("lever", s, "face=wall,powered=false"));
            }
        }
        kit.put(island, 1, 13, "cauldron");
        }
    // The price board: this week's petrol and diesel.
    const int pu = 1;
    kit.box(pu, 1, 3, pu, 4, 3, "iron_block");
    kit.box(pu + 12, 1, 3, pu + 12, 4, 3, "iron_block");
    kit.box(pu, 5, 3, pu + 12, 20, 3, "black_concrete");
    kit.box(pu, 18, 3, pu + 12, 20, 3, paint);
    kit.box(pu + 5, 19, 2, pu + 7, 19, 2, "white_concrete");
    const std::string petrol = std::to_string(170 + static_cast<int>(seed / 7 % 20)), diesel = std::to_string(150 + static_cast<int>(seed / 5 % 20));
    kit.text(pu + 1, 12, 2, petrol, "lime_concrete");
    kit.text(pu + 1, 6, 2, diesel, "yellow_concrete");
    const Kit behind = kit.part(pu, 0, pu + 12, 3, 2);
    behind.text(1, 12, -1, petrol, "lime_concrete");
    behind.text(1, 6, -1, diesel, "yellow_concrete");
    // The shop.
    Shell shell = looks.civic[seed % looks.civic.size()];
    shell.wall = Mix(kit.id("white_concrete"));
    shell.bay = 5;
    const int s0 = cu - 3, s1 = width - 3, sv = 24, back = 34;
    storey(kit, s0, sv, s1, back, 0, 5, shell);
    flat_roof(kit, s0, sv, s1, back, 5, shell);
    kit.box(s0, 4, sv - 1, s1, 4, sv - 1, paint);
    const int door = (s0 + s1) / 2;
    grand_entrance(kit, door, sv, 0, shell, 2);
    const Kit inside = kit.part(s0 + 1, sv + 1, s1 - 1, back - 1);
    fit_room(inside, RoomKind::grocer, door - s0 - 1, seed);
    kit.spot("fuel station shop", door, 0, sv + 2);
    board(kit, door, 6, sv, "FUEL", "white_concrete", paint);
    // The car wash: in at the front and out at the back, between rolling brushes.
    const int w0 = 3, w1 = 11, wv0 = 22, wv1 = 33;
    for (int v = wv0; v <= wv1; ++v) {
        for (const int u : {w0, w1}) {
            kit.box(u, 1, v, u, 5, v, (v - wv0) % 4 == 0 ? "white_concrete" : "light_blue_stained_glass");
        }
        kit.box(w0, 6, v, w1, 6, v, v % 4 == 0 ? "sea_lantern" : "white_concrete");
        kit.box(w0 + 2, 0, v, w1 - 2, 0, v, v % 2 == 0 ? "iron_block" : "smooth_stone");
        if (v % 4 == 1) {
            for (const int u : {w0 + 1, w1 - 1}) {
                kit.box(u, 1, v, u, 4, v, v % 8 == 1 ? "blue_wool" : "red_wool");
            }
        }
        if (v % 4 == 3) {
            kit.box(w0 + 1, 5, v, w1 - 1, 5, v, "blue_wool");
        }
    }
    kit.box(w0 - 1, 6, wv0 - 1, w1 + 1, 7, wv0 - 1, paint);
    kit.spot("car wash", (w0 + w1) / 2, 0, (wv0 + wv1) / 2);
    // Air and water, tank covers, and parking for the staff.
    kit.box(width - 3, 1, 21, width - 3, 2, 21, "iron_block");
    kit.put(width - 4, 1, 21, "water_cauldron[level=3]");
    for (int u = cu - 6; u <= cu + 6; u += 4) {
        kit.put(u, 0, 21, "iron_trapdoor[facing=north,half=top,open=false]");
        kit.put(u, -1, 21, "iron_block");
    }
    paint_bays(kit, 2, 14, depth - 6, 0);
    for (int u = 17; u < width - 2; u += 6) {
        kit.tree(u, depth - 3, Tree::birch, hash_at(seed, u, 0, 0));
    }
}

void build_hotel(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth(), middle = width / 2;
    kit.box(0, 0, 0, width - 1, 0, depth - 1, looks.pavement);
    // Cars set down guests under a wide canopy.
    kit.box(2, 0, 0, width - 3, 0, 4, looks.asphalt);
    kit.box(middle - 7, 0, 0, middle + 7, 0, 1, "grass_block[snowy=false]");
    for (int u = middle - 7; u <= middle + 7; ++u) {
        kit.put(u, 1, 0, u % 3 == 0 ? "flowering_azalea" : "red_tulip");
    }
    drive_in(kit, looks, 3, 8);
    drive_in(kit, looks, width - 9, width - 4);
    Shell shell = looks.civic[(seed + 1) % looks.civic.size()];
    shell.bay = 4;
    const int floors = 9 + static_cast<int>(seed % 4);
    std::vector<int> rises(static_cast<std::size_t>(floors), 4);
    rises[0] = 6;
    const Wing wing{4, 8, width - 5, 28, rises, 6, 7};
    const int top = corridor_building(kit, wing, shell, "hotel", [&](const Room& room) {
        const Kit inside = kit.raised(room.h).part(room.u0, room.v0, room.u1, room.v1, room.at_front ? 2 : 0);
        static constexpr std::array kGround{RoomKind::cafe, RoomKind::lounge, RoomKind::cafe, RoomKind::gym, RoomKind::office};
        const RoomKind kind = room.floor > 0 ? RoomKind::hotel : kGround[static_cast<std::size_t>(room.index + (room.at_front ? 0 : 2)) % kGround.size()];
        fit_room(inside, kind, room.at_front ? room.u1 - room.door_u : room.door_u - room.u0, hash_at(seed, room.u0, room.floor, room.v0));
    });
    // Balconies run up the front between two tall fins.
    int h = rises[0];
    for (int floor = 1; floor < floors; ++floor, h += 4) {
        for (int u = 6; u < width - 6; ++u) {
            if (std::abs(u - middle) > 3) {
                kit.put(u, h, 7, shell.band);
                kit.put(u, h, 6, shell.band);
                if (kit.empty(u, h + 1, 6)) {
                    kit.put(u, h + 1, 6, looks.towers[0].rail);
                }
            }
        }
    }
    for (const int side : {-4, 4}) {
        kit.box(middle + side, 6, 6, middle + side, top + 3, 7, looks.towers[1].band);
    }
    for (int v = 3; v <= 7; ++v) {
        for (int u = middle - 6; u <= middle + 6; ++u) {
            const bool edge = v == 3 || std::abs(u - middle) == 6;
            kit.put(u, 5, v, edge ? "gold_block" : (u - middle) % 4 == 0 && v == 5 ? "sea_lantern" : "smooth_quartz");
        }
    }
    for (const int u : {middle - 6, middle + 6}) {
        kit.box(u, 1, 3, u, 4, 3, "quartz_pillar[axis=y]");
    }
    kit.box(middle - 1, 0, 5, middle + 1, 0, 9, "red_terracotta");
    board(kit, middle, top + 2, 8, "HOTEL", "yellow_concrete", "black_concrete");
    // A bar on the roof.
    for (int u = middle + 8; u < width - 7; u += 4) {
        kit.furnish(u, top + 1, 14, "spruce_fence");
        kit.furnish(u, top + 2, 14, "spruce_pressure_plate[powered=false]");
        kit.furnish(u - 1, top + 1, 14, kit.stairs("birch", Side::left));
        kit.furnish(u + 1, top + 1, 14, kit.stairs("birch", Side::right));
    }
    // Behind: the pool where there is room, and parking.
    if (depth > 45) {
        for (int v = 31; v <= 40; ++v) {
            for (int u = 6; u <= width - 16; ++u) {
                const bool edge = v == 31 || v == 40 || u == 6 || u == width - 16;
                kit.put(u, 0, v, edge ? "smooth_quartz" : "water[level=0]");
                kit.put(u, -1, v, edge ? "smooth_quartz" : "light_blue_concrete");
            }
        }
        for (int v = 32; v < 40; v += 3) {
            kit.put(width - 13, 1, v, kit.stairs("birch", Side::right));
            kit.put(width - 14, 1, v, "birch_slab[type=bottom]");
            kit.box(width - 11, 1, v, width - 11, 2, v, "birch_fence");
            kit.box(width - 12, 3, v - 1, width - 10, 3, v + 1, v % 2 == 0 ? "red_wool_slab[type=bottom]" : "white_wool_slab[type=bottom]");
        }
    }
    kit.box(1, 0, depth - 8, width - 2, 0, depth - 1, looks.asphalt);
    paint_bays(kit, 2, width - 2, depth - 6, 0);
    kit.spot("hotel garden", 3, 0, 31);
}

void build_station(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth(), middle = width / 2;
    kit.box(0, 0, 0, width - 1, 0, depth - 1, looks.pavement);
    kit.box(0, 0, 2, width - 1, 0, 24, looks.asphalt);
    drive_in(kit, looks, 1, 6);
    drive_in(kit, looks, width - 7, width - 2);
    kit.box(1, 0, 0, 6, 0, 1, looks.asphalt);
    kit.box(width - 7, 0, 0, width - 2, 0, 1, looks.asphalt);
    // Platforms for buses, each under a wing-shaped roof.
    int number = 1;
    for (const int v : {8, 16}) {
        kit.box(7, 0, v, width - 8, 0, v + 3, looks.pavement);
        for (int u = 7; u <= width - 8; ++u) {
            kit.put(u, 0, v, "yellow_concrete");
            kit.put(u, 5, v, "white_concrete_slab[type=bottom]");
            kit.put(u, 4, v + 1, "white_concrete_slab[type=top]");
            kit.put(u, 4, v + 2, u % 6 == 0 ? "sea_lantern" : "white_concrete");
            kit.put(u, 5, v + 3, "white_concrete_slab[type=bottom]");
            if (u % 8 == 3) {
                kit.box(u, 1, v + 2, u, 3, v + 2, "iron_block");
            } else if (u % 8 == 5 || u % 8 == 6) {
                kit.put(u, 1, v + 2, kit.stairs("spruce", Side::back));
            }
        }
        kit.box(8, 6, v + 1, 12, 10, v + 1, "blue_concrete");
        kit.text(9, 6, v, std::to_string(number++), "white_concrete");
        kit.spot("bus platform", middle, 0, v + 1);
    }
    for (int v = 4; v <= 20; v += 8) {
        for (int u = 8; u <= width - 9; ++u) {
            if (u % 12 == 7) {
                kit.box(u, 0, v, u, 0, v + 3, "yellow_concrete");
            }
        }
    }
    kit.box(middle - 1, 0, 2, middle + 1, 0, 26, "white_concrete");
    for (int v = 2; v <= 26; v += 2) {
        kit.box(middle - 1, 0, v, middle + 1, 0, v, looks.pavement);
    }
    // The hall: glass between stone piers under one great curved roof.
    Shell shell = looks.civic[(seed + 1) % looks.civic.size()];
    shell.bay = 5;
    shell.sill = 1;
    shell.floor = "polished_andesite";
    constexpr int kHigh = 7;
    const int u0 = 2, u1 = width - 3, v0 = 27, v1 = depth - 2;
    storey(kit, u0, v0, u1, v1, 0, kHigh, shell);
    const double mid = (v0 + v1) / 2.0, half = (v1 - v0) / 2.0 + 1;
    for (int u = u0 - 1; u <= u1 + 1; ++u) {
        for (int v = v0 - 1; v <= v1 + 1; ++v) {
            const double t = (v - mid) / half;
            const int rise = kHigh + static_cast<int>(std::lround(5.5 * std::sqrt(std::max(0.0, 1 - t * t))));
            const double next = (std::abs(v - mid) + 1) / half;
            const int low = std::min(rise, kHigh + static_cast<int>(std::lround(5.5 * std::sqrt(std::max(0.0, 1 - next * next)))) + 1);
            const bool rib = (u - u0) % 5 == 0;
            for (int h = std::min(low, rise); h <= rise; ++h) {
                kit.put(u, h, v, rib ? "white_concrete" : "light_blue_stained_glass");
            }
            if ((u == u0 || u == u1) && v > v0 && v < v1) {
                kit.box(u, kHigh, v, u, std::max(kHigh, low - 1), v, v % 3 == 0 ? "white_concrete" : "light_blue_stained_glass");
            }
        }
    }
    grand_entrance(kit, middle, v0, 0, shell, 0);
    board(kit, middle, kHigh, v0 - 2, "STATION", "white_concrete", "blue_concrete");
    for (const int side : {-1, 1}) {
        kit.box(middle + side * 15, 1, v0 - 2, middle + side * 15, kHigh, v0 - 2, "iron_block");
    }
    // Ticket desks and seats.
    for (int u = u1 - 9; u < u1; ++u) {
        kit.furnish(u, 1, v0 + 3, "dark_oak_planks");
        if (u % 3 == 0) {
            kit.furnish(u, 2, v0 + 3, "black_stained_glass_pane");
        }
    }
    for (int u = u1 - 9; u < u1 - 1; u += 3) {
        kit.bench(u, 1, v1 - 2, Side::back);
    }
    // A kiosk with an awning, a departures board on two posts, and trees in tubs under the glass.
    const int kiosk = middle + 6;
    kit.ring(kiosk, 1, v1 - 6, kiosk + 4, 1, v1 - 3, "spruce_planks");
    kit.box(kiosk + 1, 2, v1 - 3, kiosk + 3, 3, v1 - 3, "bookshelf");
    for (const int u : {kiosk, kiosk + 4}) {
        kit.box(u, 2, v1 - 6, u, 3, v1 - 6, "spruce_fence");
        kit.box(u, 2, v1 - 3, u, 3, v1 - 3, "spruce_planks");
    }
    for (int u = kiosk; u <= kiosk + 4; ++u) {
        kit.box(u, 4, v1 - 6, u, 4, v1 - 3, u % 2 == 0 ? "red_wool" : "white_wool");
    }
    kit.box(middle - 5, 4, v0 + 6, middle + 5, 6, v0 + 6, "black_concrete");
    for (int u = middle - 4; u <= middle + 4; ++u) {
        if (u % 4 != 0) {
            kit.put(u, 5, v0 + 6, "yellow_concrete");
        }
    }
    for (const int u : {middle - 5, middle + 5}) {
        kit.box(u, 1, v0 + 6, u, 3, v0 + 6, "iron_block");
    }
    for (int u = middle + 3; u < u1 - 10; u += 6) {
        kit.furnish(u, 1, v0 + 2, "grass_block[snowy=false]");
        kit.furnish(u, 2, v0 + 2, "flowering_azalea");
        kit.furnish(u + 1, 1, v0 + 2, kit.stairs("spruce", Side::left));
    }
    // Down to the trains: tiled walls, one platform between two tracks.
    constexpr int kDeep = 10;  // platform below the street
    const int p0 = 28, p1 = std::min(depth - 3, 40), pm = (p0 + p1) / 2;
    kit.box(1, -kDeep - 2, p0 - 1, width - 2, -kDeep + 5, p1 + 1, "smooth_stone");
    kit.ring(1, -kDeep + 1, p0 - 1, width - 2, -kDeep + 4, p1 + 1, "white_concrete");
    kit.ring(1, -kDeep + 2, p0 - 1, width - 2, -kDeep + 2, p1 + 1, "blue_concrete");
    kit.clear(2, -kDeep + 1, p0, width - 3, -kDeep + 4, p1);
    for (int u = 2; u <= width - 3; ++u) {
        for (int v = p0; v <= p1; ++v) {
            if (std::abs(v - pm) > 2) {
                kit.put(u, -kDeep, v, air);
                kit.put(u, -kDeep - 1, v, "stone");
                if (std::abs(v - pm) == 4) {
                    kit.put(u, -kDeep, v, dx(kit.dir(Side::right)) != 0 ? "rail[shape=east_west]" : "rail[shape=north_south]");
                }
            } else {
                kit.put(u, -kDeep, v, std::abs(v - pm) == 2 ? "yellow_concrete" : "polished_andesite");
            }
            if (u % 5 == 2 && v == pm) {
                kit.put(u, -kDeep + 5, v, "sea_lantern");
            }
        }
    }
    for (const int u : {1, width - 2}) {
        for (const int side : {-4, 4}) {
            kit.box(u, -kDeep, pm + side - 1, u, -kDeep + 3, pm + side + 1, "black_concrete");  // the tunnels go on in the dark
        }
    }
    const int steps = kDeep, foot = u0 + 3 + steps;
    // Walls round the stair shaft, then the stair through them.
    kit.box(u0 + 3, -kDeep + 5, pm - 2, foot + 4, -1, pm + 2, "white_concrete");
    kit.flight(foot, -kDeep, pm - 1, Side::left, steps, 3, "polished_andesite", true);
    for (int u = u0 + 8; u <= foot; ++u) {
        kit.clear(u, 0, pm - 1, u, 0, pm + 1);
    }
    for (int i = 0; i < steps; ++i) {
        const int u = foot - i, h = -kDeep + 1 + i;
        kit.clear(u, h + 1, pm - 1, u, std::max(h + 4, 0), pm + 1);
    }
    for (int u = u0 + 5; u <= foot + 1; ++u) {
        for (const int v : {pm - 2, pm + 2}) {
            kit.put(u, 1, v, "glass_pane");
        }
    }
    for (int v = pm - 2; v <= pm + 2; ++v) {
        kit.put(foot + 1, 1, v, "glass_pane");
    }
    for (int u = foot + 6; u < width - 4; u += 6) {
        kit.bench(u, -kDeep + 1, pm, Side::back);
        kit.furnish(u + 3, -kDeep + 1, pm, "smooth_stone");
        for (int h = 2; h <= 4; ++h) {
            kit.furnish(u + 3, -kDeep + h, pm, h == 2 ? "blue_concrete" : "smooth_stone");
        }
    }
    kit.spot("station hall", middle, 0, v0 + 3);
    kit.spot("underground platform", width - 6, -kDeep, pm + 1);
}

void build_construction(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth();
    kit.box(0, 0, 0, width - 1, 0, depth - 1, kit.world().mix({{"coarse_dirt", 4}, {"dirt", 2}, {"packed_mud", 2}}));
    drive_in(kit, looks, 6, 11);
    // A painted hoarding with a gate in it.
    for (int u = 0; u < width; ++u) {
        for (const int v : {0, depth - 1}) {
            if (v == 0 && u >= 6 && u <= 11) {
                continue;
            }
            kit.box(u, 1, v, u, 2, v, u % 5 == 0 ? "spruce_planks" : (u / 5) % 2 == 0 ? "blue_concrete" : "white_concrete");
        }
    }
    for (int v = 0; v < depth; ++v) {
        for (const int u : {0, width - 1}) {
            kit.box(u, 1, v, u, 2, v, v % 5 == 0 ? "spruce_planks" : (v / 5) % 2 == 0 ? "blue_concrete" : "white_concrete");
        }
    }
    for (int v = 0; v < 18; ++v) {
        kit.box(6, 0, v, 11, 0, v, looks.asphalt);
    }
    // The frame: slabs on columns, each floor less finished than the one below.
    constexpr int kRise = 4;
    const int floors = 6, f0 = 5, f1 = width - 13, g0 = 15, g1 = depth - 7;
    const Mix concrete = kit.world().mix({{"light_gray_concrete", 5}, {"smooth_stone", 1}, {"andesite", 1}});
    for (int floor = 0; floor <= floors; ++floor) {
        const int h = floor * kRise;
        for (int v = g0; v <= g1; ++v) {
            for (int u = f0; u <= f1; ++u) {
                const bool poured = floor < floors || noise2(seed, u / 7.0, v / 7.0) > 0.42 || std::abs(v - (g0 + g1) / 2) < 6;
                if (poured) {
                    kit.put(u, h, v, concrete);
                }
                const bool column = (u - f0) % 6 == 0 && (v - g0) % 6 == 0;
                if (column && floor < floors) {
                    kit.box(u, h + 1, v, u, h + kRise - 1, v, concrete);
                } else if (column && poured) {
                    kit.box(u, h + 1, v, u, h + 2, v, "iron_bars");  // steel waiting for the next pour
                }
                const bool edge = u == f0 || u == f1 || v == g0 || v == g1;
                if (edge && !column && floor < 2) {
                    // The lowest floors already have walls and windows.
                    const int along = (u == f0 || u == f1) ? v - g0 : u - f0;
                    kit.box(u, h + 1, v, u, h + kRise - 1, v, along % 6 == 3 && v != g0 ? kit.id("light_blue_stained_glass") : kit.id("bricks"));
                } else if (edge && !column && floor < floors && floor > 1) {
                    kit.put(u, h + 1, v, u % 2 == 0 ? "orange_stained_glass_pane" : "iron_bars");
                }
            }
        }
    }
    kit.clear(8, 1, g0, 9, 3, g0);
    std::vector<int> rises(static_cast<std::size_t>(floors), kRise);
    const int su = (f0 + f1) / 2 - 4, sv = (g0 + g1) / 2 - 2;
    kit.stairwell(su, 0, sv, rises, concrete, "stone", true);
    kit.spot("building site floor", su + 1, 3 * kRise, sv - 2);
    // Scaffolding up the front, on its own feet.
    for (int u = f0; u <= f1; u += 3) {
        for (int h = 1; h <= floors * kRise - 2; ++h) {
            kit.put(u, h, g0 - 2, "scaffolding[bottom=false,distance=0,waterlogged=false]");
        }
    }
    for (int h = kRise; h < floors * kRise; h += kRise) {
        for (int u = f0; u <= f1; ++u) {
            if ((u - f0) % 3 != 0) {
                kit.put(u, h, g0 - 2, "spruce_slab[type=top]");
            }
            kit.put(u, h, g0 - 1, "spruce_slab[type=top]");
        }
    }
    kit.clear(7, 1, g0 - 2, 10, 3, g0 - 1);
    // The tower crane: a lattice mast, a long arm over the site and a short one with weights.
    const int cu = width - 7, cv = (g0 + g1) / 2, tall = floors * kRise + 20;
    kit.box(cu - 2, 0, cv - 2, cu + 2, 1, cv + 2, "smooth_stone");
    for (int h = 2; h <= tall; ++h) {
        for (const int a : {-1, 1}) {
            for (const int b : {-1, 1}) {
                kit.put(cu + a, h, cv + b, "yellow_concrete");
            }
            kit.put(cu + a, h, cv, h % 4 == (a > 0 ? 0 : 2) ? "yellow_concrete" : "iron_bars");
            kit.put(cu, h, cv + a, h % 4 == (a > 0 ? 1 : 3) ? "yellow_concrete" : "iron_bars");
        }
    }
    kit.box(cu - 1, tall + 1, cv - 1, cu + 1, tall + 1, cv + 1, "yellow_concrete");
    const int reach = std::min(cu - 2, 32);
    for (int i = -8; i <= reach; ++i) {
        const int u = cu - i;
        if (u >= width) {
            continue;
        }
        kit.put(u, tall + 2, cv - 1, "yellow_concrete");
        kit.put(u, tall + 2, cv + 1, "yellow_concrete");
        kit.put(u, tall + 2, cv, i % 2 == 0 ? "yellow_concrete" : "iron_bars");
        if (i > -8 && i < reach) {
            kit.put(u, tall + 3, cv, i % 3 == 0 ? "yellow_concrete" : "iron_bars");
            kit.put(u, tall + 4, cv, "yellow_concrete");
        }
    }
    kit.box(cu, tall + 5, cv, cu, tall + 9, cv, "yellow_concrete");
    kit.put(cu, tall + 10, cv, "redstone_block");
    for (int i = 1; i < 14; ++i) {
        kit.put(cu - i, tall + 9 - i / 3, cv, "iron_bars");
    }
    kit.box(std::min(width - 1, cu + 5), tall, cv - 1, std::min(width - 1, cu + 6), tall + 1, cv + 1, "gray_concrete");
    kit.box(cu - 3, tall - 1, cv - 3, cu - 1, tall + 1, cv - 2, "white_concrete");
    kit.box(cu - 3, tall, cv - 3, cu - 3, tall + 1, cv - 2, "light_blue_stained_glass");
    const int hook = cu - 20;
    kit.box(hook, floors * kRise + 7, cv, hook, tall + 1, cv, "iron_chain[axis=y]");
    kit.box(hook - 2, floors * kRise + 6, cv, hook + 2, floors * kRise + 6, cv, "iron_block");
    // Cabins, and heaps of what is needed next.
    for (const int h : {0, 4}) {
        const std::string_view paint = h == 0 ? "white_concrete" : "light_blue_concrete";
        kit.box(width - 12, h, 3, width - 4, h, 7, "smooth_stone");
        kit.ring(width - 12, h + 1, 3, width - 4, h + 3, 7, paint);
        kit.box(width - 9, h + 2, 3, width - 6, h + 2, 3, "glass");
        kit.door(width - 11, h + 1, 3, Side::back, "spruce");
        kit.furnish(width - 7, h + 1, 5, "birch_slab[type=top]");
        kit.furnish(width - 8, h + 1, 5, kit.stairs("birch", Side::left));
    }
    kit.box(width - 12, 8, 3, width - 4, 8, 7, "smooth_stone_slab[type=bottom]");
    kit.box(width - 12, 4, 1, width - 4, 4, 2, "spruce_slab[type=top]");
    kit.flight(width - 16, 0, 2, Side::right, 4, 1, "spruce", false);
    kit.clear(width - 12, 5, 2, width - 12, 7, 2);
    kit.spot("site office", width - 10, 4, 4);
    kit.box(14, 1, 3, 17, 2, 5, "bricks");
    kit.box(15, 3, 3, 16, 3, 5, "bricks");
    kit.box(14, 1, 8, 20, 1, 9, "stripped_spruce_log[axis=x]");
    kit.box(15, 2, 8, 19, 2, 8, "stripped_spruce_log[axis=x]");
    kit.box(2, 1, 5, 3, 1, 12, "iron_block");
    kit.box(2, 2, 6, 2, 2, 11, "iron_block");
    for (int v = -2; v <= 2; ++v) {
        for (int u = -3; u <= 3; ++u) {
            const int high = 3 - static_cast<int>(std::hypot(u, v * 1.3));
            for (int h = 1; h <= high; ++h) {
                kit.put(width - 6 + u, h, 11 + v, "packed_mud");
            }
        }
    }
}

namespace {

void silo(const Kit& kit, int cu, int cv, int tall, std::string_view skin) {
    for (int v = -3; v <= 3; ++v) {
        for (int u = -3; u <= 3; ++u) {
            const double far = std::hypot(u, v);
            for (int h = 1; h <= tall; ++h) {
                if (far < 3.4 && (far > 2.3 || h == tall)) {
                    kit.put(cu + u, h, cv + v, h % 6 == 0 ? "light_gray_concrete" : skin);
                }
            }
            for (int h = 1; h <= 3; ++h) {
                if (far < 3.4 - h && far >= 2.4 - h) {
                    kit.put(cu + u, tall + h, cv + v, "light_gray_concrete");
                }
            }
        }
    }
    for (int h = 1; h <= tall; ++h) {
        kit.put(cu, h, cv - 4, kit.facing("ladder", Side::front));
    }
}

}  // namespace

void build_industry(const Kit& kit, const CityLooks& looks, std::uint64_t seed) {
    const int width = kit.width(), depth = kit.depth();
    const bool works = seed % 2 == 0;
    kit.box(0, 0, 0, width - 1, 0, depth - 1, looks.asphalt);
    drive_in(kit, looks, 4, 12);
    drive_in(kit, looks, width - 13, width - 5);
    const bool brick = looks.character == Character::brick;
    Shell shell = looks.civic[1];
    shell.wall = brick ? kit.world().mix({{"bricks", 6}, {"granite", 1}}) : works ? kit.world().mix({{"light_gray_concrete", 6}, {"light_gray_terracotta", 1}}) : kit.world().mix({{"light_blue_terracotta", 1}});
    shell.pier = brick ? "stone_bricks" : "gray_concrete";
    shell.band = brick ? "stone_bricks" : "gray_concrete";
    shell.base = "smooth_stone";
    shell.glass = "light_gray_stained_glass";
    shell.trim = brick ? "stone_brick" : "polished_deepslate";
    shell.floor = "smooth_stone";
    shell.sill = 5;
    shell.bay = 9;
    constexpr int kHigh = 9;
    const int u0 = 2, u1 = works ? width - 13 : width - 3, v0 = 15, v1 = depth - 3;
    storey(kit, u0, v0, u1, v1, 0, kHigh, shell);
    // A sawtooth roof lets in the north light.
    kit.ring(u0, kHigh, v0, u1, kHigh, v1, shell.band);
    constexpr int kTooth = 6;
    for (int v = v0; v <= v1; ++v) {
        const int along = (v - v0) % kTooth;
        for (int u = u0; u <= u1; ++u) {
            const bool gable = u == u0 || u == u1;
            if (along == 0) {
                kit.box(u, kHigh, v, u, kHigh + 3, v, gable || u % 4 == 0 ? kit.id(shell.band) : kit.id("light_blue_stained_glass"));
            } else {
                const int h = kHigh + 3 - (along - 1) / 2;
                kit.put(u, h, v, along % 2 == 1 ? "polished_deepslate" : "polished_deepslate_slab[type=bottom]");
                if (gable) {
                    kit.box(u, kHigh, v, u, h - 1, v, shell.wall);
                }
            }
        }
    }
    // Loading doors for three lorries, a small door for people.
    for (int n = 0; n < 3; ++n) {
        const int u = 5 + n * 9;
        kit.clear(u, 1, v0 - 1, u + 3, 5, v0);
        kit.box(u, 5, v0, u + 3, 5, v0, "light_gray_concrete");
        kit.box(u - 1, 1, v0 - 1, u - 1, 5, v0 - 1, "yellow_concrete");
        kit.box(u + 4, 1, v0 - 1, u + 4, 5, v0 - 1, "yellow_concrete");
        kit.box(u - 1, 6, v0 - 2, u + 4, 6, v0 - 1, "smooth_stone_slab[type=bottom]");
        kit.box(u, 0, v0, u + 3, 0, v0, "smooth_stone");
        for (int v = 5; v < v0; ++v) {
            kit.put(u - 1, 0, v, "yellow_concrete");
            kit.put(u + 4, 0, v, "yellow_concrete");
        }
    }
    kit.spot(works ? "works floor" : "depot floor", 7, 0, v0 + 2);
    if (works) {
        // Machines in rows, a chimney and silos.
        for (int v = v0 + 5; v < v1 - 2; v += 5) {
            for (int u = u0 + 3; u < u1 - 3; u += 6) {
                kit.box(u, 1, v, u + 2, 1, v + 1, "iron_block");
                kit.put(u, 2, v, kit.facing("blast_furnace", Side::front, "lit=true"));
                kit.put(u + 1, 2, v, "waxed_copper_block");
                kit.put(u + 1, 3, v, "waxed_copper_grate");
                kit.put(u + 2, 2, v, kit.facing("lever", Side::front, "face=floor,powered=false"));
                kit.put(u + 2, 2, v + 1, "hopper[enabled=true,facing=down]");
            }
        }
        silo(kit, width - 6, 20, 17, "white_concrete");
        if (depth > 44) {
            silo(kit, width - 6, 29, 14, "light_gray_terracotta");
        }
        const int cu = width - 6, cv = depth - 7;
        for (int h = 1; h <= 34; ++h) {
            const double r = 2.9 - h * 0.035;
            for (int v = -3; v <= 3; ++v) {
                for (int u = -3; u <= 3; ++u) {
                    const double far = std::hypot(u, v);
                    if (far < r && far >= r - 1.1) {
                        kit.put(cu + u, h, cv + v, h > 28 && h % 4 < 2 ? "white_concrete" : h > 26 ? "red_concrete" : "bricks");
                    }
                }
            }
        }
        kit.put(cu, 33, cv, kit.facing("campfire", Side::front, "lit=true,signal_fire=true,waterlogged=false"));
        kit.box(cu - 1, 32, cv, cu + 1, 32, cv, "bricks");
        kit.put(cu, 32, cv, "hay_block[axis=y]");  // makes the smoke rise higher
        kit.box(u1 + 1, 7, cv, cu - 3, 7, cv, "waxed_exposed_copper");
        kit.box(u1 + 1, 6, 20, width - 10, 6, 20, "waxed_exposed_copper");
    } else {
        // High racks with a stock of everything.
        static constexpr std::array kStock{"barrel[facing=up]", "spruce_planks", "white_shulker_box[facing=up]", "hay_block[axis=y]", "blue_shulker_box[facing=up]", "oak_planks"};
        for (int u = u0 + 4; u < u1 - 2; u += 5) {
            for (int v = v0 + 5; v < v1 - 2; ++v) {
                for (int h = 1; h <= 6; ++h) {
                    const bool shelf = h % 3 == 0;
                    kit.put(u, h, v, shelf ? "orange_concrete" : v % 5 == 0 ? "iron_bars" : hash_at(seed, u, h / 3, v / 2) % 6 == 0 ? "air" : kStock[hash_at(seed, u, h, v / 2) % kStock.size()]);
                }
            }
        }
        if (width > 45) {
            silo(kit, width - 6, 7, 12, "white_concrete");
        }
    }
    board(kit, works ? 14 : width / 2, kHigh + 3, v0 - 1, works ? "WORKS" : "DEPOT", "white_concrete", works ? "gray_concrete" : "orange_concrete");
    for (int u = 0; u < width; ++u) {
        kit.put(u, 1, depth - 1, u % 6 == 0 ? "polished_deepslate_wall" : "iron_bars");
    }
}

}  // namespace metro

#include "shops/lots.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <format>
#include <string>

#include "country/props.hpp"
#include "shops/letters.hpp"

namespace shops {

namespace {

constexpr int kShed = 10;  // height of a large shop's roof

struct Lot {
    World& w;
    Kit k;
    std::uint64_t seed;
    std::vector<Notice>* notices;
    int width, depth;

    std::uint64_t own(int a, int b = 0, int c = 0) const { return hash_at(seed, a, b, c); }
    Shop shop(const Kit& room, const Brand& b, int n = 0) const { return {room, b, own(77, n), notices}; }

    void ground(std::string_view what) const {
        k.box(0, -2, 0, width - 1, -1, depth - 1, "dirt");
        k.box(0, 0, 0, width - 1, 0, depth - 1, what);
    }

    void car(int u, int v, Side nose, Rng& rng) const {
        const Dir ahead = k.dir(nose);
        parked_car(::Plot(w, k.x(u - 4 * du(nose), v - 4 * dv(nose)), k.ground(), k.z(u - 4 * du(nose), v - 4 * dv(nose)), ahead), car_colour(rng));
    }

    // Two rows of bays with an aisle between, from v0 on: 17 deep. Drives lead in from the street at both ends.
    void parking(int v0, double filled) const {
        Rng rng(own(1));
        k.box(0, 0, 0, width - 1, 0, v0 + 16, "gray_concrete");
        k.box(8, 0, 0, width - 9, 0, v0 - 1, "grass_block[snowy=false]");
        for (int u = 10; u < width - 10; u += 9) {
            k.tree(u, v0 / 2, u % 2 == 0 ? Tree::birch : Tree::oak, own(2, u));
        }
        for (const int v : {v0, v0 + 12}) {
            for (int u = 9; u + 4 <= width - 9; u += 4) {
                k.box(u, 0, v, u, 0, v + 4, "white_concrete");
                k.box(u + 4, 0, v, u + 4, 0, v + 4, "white_concrete");
                if (std::abs(u + 2 - width / 2) < 4 && v > v0) {
                    continue;  // people walk through here
                }
                if (rng.chance(filled)) {
                    car(v == v0 ? u + 3 : u + 1, v == v0 ? v : v + 4, v == v0 ? Side::front : Side::back, rng);
                }
            }
        }
        for (int u = 9; u < width - 8; u += 20) {
            k.lamp(u, v0 + 5);
        }
    }

    // A large hall with a flat roof: walls with ribs that stand proud, a glass front in the middle and the name above it.
    void shed(const Brand& b, int u0, int v0, int u1, int v1, std::string_view wall, std::string_view rib, int door, int door_half, int high = kShed) const {
        k.box(u0, 0, v0, u1, 0, v1, "smooth_stone");
        k.clear(u0 + 1, 1, v0 + 1, u1 - 1, high - 1, v1 - 1);
        k.ring(u0, 1, v0, u1, high, v1, wall);
        k.box(u0 + 1, high, v0 + 1, u1 - 1, high, v1 - 1, "light_gray_concrete");
        k.ring(u0, high + 1, v0, u1, high + 1, v1, std::string(b.board));
        for (int u = u0; u <= u1; u += 5) {
            k.box(u, 1, v0 - 1, u, high, v0 - 1, rib);
            k.box(u, 1, v1 + 1, u, high, v1 + 1, rib);
        }
        for (int v = v0; v <= v1; v += 5) {
            k.box(u0 - 1, 1, v, u0 - 1, high, v, rib);
            k.box(u1 + 1, 1, v, u1 + 1, high, v, rib);
        }
        k.ring(u0 - 1, high, v0 - 1, u1 + 1, high, v1 + 1, rib);
        const int half = std::max(door_half + 4, width_of(b.letters, Face::large) / 2 + 3);
        const int a = std::max(u0 + 1, door - half), c = std::min(u1 - 1, door + half);
        for (int u = a; u <= c; ++u) {
            k.box(u, 1, v0 - 1, u, 4, v0 - 1, air);
            for (int h = 1; h <= 3; ++h) {
                k.put(u, h, v0, (u - a) % 5 == 0 ? "white_concrete" : "glass");
            }
            // A canopy over the way in.
            for (int out = 1; out <= 3; ++out) {
                k.put(u, 4, v0 - out, out == 3 ? std::string(b.board) : (u - a) % 5 == 2 && out == 2 ? "sea_lantern" : "smooth_quartz");
            }
            if ((u - a) % 10 == 0) {
                k.box(u, 1, v0 - 3, u, 3, v0 - 3, "white_concrete");
            }
        }
        k.clear(door - door_half, 1, v0, door + door_half, 3, v0);
        k.clear(door - door_half, 1, v0 - 3, door + door_half, 3, v0 - 1);
        const bool large = width_of(b.letters, Face::large) + 2 <= u1 - u0;
        const Face face = large ? Face::large : Face::small;
        board(k, door, high - 4, v0 - 2, b.letters, face, b.board, b.board, 1);
        write(k, door - width_of(b.letters, face) / 2, high - 3, v0 - 3, b.letters, face, b.paint);
        k.box(door - width_of(b.letters, face) / 2, high - 2, v0 - 1, door + width_of(b.letters, face) / 2, high - 2, v0 - 1, "iron_block");
        metro::roof_plant(k, u0 + 1, v0 + 6, u1 - 1, v1 - 1, high, own(3));
        k.spot(std::string(b.name) + " door", door, 0, v0);
        k.spot(std::string(b.name) + " footpath", door, 0, v0 - 4);
    }

    // A tall sign at the street.
    void pylon(const Brand& b, int u, int high) const {
        const int wide = width_of(b.letters, Face::small) + 2;
        for (const int a : {u, u + wide - 1}) {
            k.box(a, 1, 1, a, high, 1, "gray_concrete");
        }
        k.box(u, high, 1, u + wide - 1, high + 6, 1, std::string(b.board));
        write(k, u + 1, high + 1, 0, b.letters, Face::small, b.paint);
    }
};

const Brand& pick(std::string_view name, std::uint64_t seed, std::initializer_list<std::string_view> from) {
    return brand(name.empty() ? *(from.begin() + static_cast<std::ptrdiff_t>(seed % from.size())) : name);
}

void supermarket_lot(const Lot& l, const Brand& b) {
    l.ground("light_gray_concrete");
    l.parking(4, 0.5);
    const int v0 = 27, u0 = 2, u1 = l.width - 3, v1 = l.depth - 3, door = u0 + 9;
    l.shed(b, u0, v0, u1, v1, b.name == "ALDI" ? "light_gray_concrete" : "white_concrete", b.name == "Woolworths" ? "stripped_oak_wood[axis=y]" : "light_gray_concrete", l.width / 2, 1);
    // The way in is on the left, where the fruit is; the middle of the front is glass.
    for (int u = door - 4; u <= door + 4; ++u) {
        l.k.box(u, 1, v0 - 1, u, 3, v0, air);
    }
    for (int u = door - 5; u <= door + 5; ++u) {
        l.k.box(u, 4, v0 - 2, u, 4, v0 - 1, "smooth_quartz");
        l.k.put(u, 4, v0 - 3, std::string(b.board));
    }
    const bool aldi = b.name == "ALDI";
    fit_supermarket(l.shop(l.k.part(u0 + 1, v0 + 1, u1 - 1, v1 - 1), b), {.door0 = 4, .door1 = 12, .high = 9, .deli = !aldi && u1 - u0 > 50, .bakery = !aldi, .special_buys = aldi});
    // The dock at the back is reached down the side.
    const int back = (u1 - u0 - 1) / 2 + u0 + 1;
    l.k.door(back, 1, v1, Side::front, "spruce");
    trolleys(l.k, l.width / 2 - 2, v0 - 5, 5, Side::right);
    l.pylon(b, 10, 9);
}

void hardware_lot(const Lot& l) {
    const Brand& b = brand("Bunnings");
    const Kit& k = l.k;
    l.ground("light_gray_concrete");
    l.parking(4, 0.6);
    constexpr int kHigh = 13, kNursery = 20;
    const int v0 = 28, u0 = 2, u1 = l.width - 3 - kNursery, v1 = l.depth - 3, door = u0 + (u1 - u0) / 2;
    l.shed(b, u0, v0, u1, v1, "green_terracotta", "green_concrete", door, 3, kHigh);
    for (int u = u0; u <= u1; ++u) {
        k.put(u, kHigh + 2, v0, "red_concrete");
    }
    // Racks up to the roof, with aisles wide enough for a trolley of timber.
    const Kit room = k.part(u0 + 1, v0 + 1, u1 - 1, v1 - 1);
    const int w = room.width(), d = room.depth();
    static constexpr std::array kStock{"oak_planks", "spruce_planks", "bricks", "stripped_oak_wood[axis=y]", "iron_block", "white_concrete", "barrel[facing=up,open=false]", "light_gray_wool", "red_terracotta", "yellow_concrete", "blue_concrete", "stone_bricks"};
    for (int v = 2; v < d; v += 6) {
        for (int u = 2; u < w; u += 6) {
            room.put(u, kHigh, v, "sea_lantern");
            room.put(u + 1 < w ? u + 1 : u, kHigh, v, "sea_lantern");
        }
    }
    int aisle = 0;
    for (int u = 3; u + 1 < w - 3; u += 7) {
        for (int v = 11; v < d - 3; ++v) {
            const bool post = (v - 11) % 6 == 0;
            for (const int side : {0, 1, 2}) {
                for (int h = 1; h <= 6; ++h) {
                    const std::string_view goods = kStock[hash_at(l.seed, u + side, h, v / 3) % kStock.size()];
                    room.put(u + side, h, v, post ? "orange_concrete" : h == 3 || h == 6 ? "smooth_stone_slab[type=bottom]" : goods);
                }
            }
        }
        ++aisle;
        if (u + 7 < w - 3) {
            room.box(u + 3, 7, 10, u + 7, 11, 10, "green_concrete");
            write(room, u + 4, 7, 9, std::to_string(aisle % 10), Face::small, "white_concrete");
            room.box(u + 5, 12, 10, u + 5, 12, 10, "iron_bars");
        }
    }
    const Shop shop = l.shop(room, b);
    for (int u = w / 2 + 6; u + 2 < w - 2; u += 4) {
        room.box(u, 1, 4, u, 1, 6, "green_concrete");
        room.put(u, 2, 4, "black_stained_glass_pane");
        shop.till("checkout", u + 1, 5, u - 1, 5);
    }
    for (int u = 2; u < w / 2 - 6; ++u) {  // the desk for paint and good advice
        room.put(u, 1, 5, u % 4 == 0 ? "red_concrete" : "smooth_quartz");
    }
    shop.till("paint desk", 4, 6, 4, 4);
    room.spot("Bunnings back aisle", w / 2, 0, d - 2);
    // The nursery beside it: plants on benches under shade cloth, open at the front.
    const int n0 = u1 + 2, n1 = l.width - 2;
    k.box(n0, 0, v0, n1, 0, v1, "packed_mud");
    k.ring(n0, 1, v0, n1, 3, v1, "green_stained_glass_pane");
    for (int v = v0; v <= v1; v += 6) {
        for (const int u : {n0, n1}) {
            k.box(u, 1, v, u, 5, v, "green_concrete");
        }
        k.box(n0, 6, v, n1, 6, v, "green_concrete");
        k.put((n0 + n1) / 2, 5, v, "sea_lantern");
    }
    static constexpr std::array kPots{"potted_azalea_bush", "potted_flowering_azalea_bush", "potted_fern", "potted_red_tulip", "potted_cornflower", "potted_oak_sapling", "potted_cactus", "potted_bamboo"};
    for (int u = n0 + 2; u < n1 - 1; u += 4) {
        for (int v = v0 + 9; v < v1 - 2; ++v) {
            k.put(u, 1, v, "spruce_slab[type=top]");
            k.put(u, 2, v, kPots[hash_at(l.seed, u, 4, v / 2) % kPots.size()]);
            k.put(u + 1, 1, v, v % 3 == 0 ? "azalea" : "moss_block");
        }
    }
    const int gate = (n0 + n1) / 2;
    k.clear(gate - 1, 1, v0, gate + 1, 3, v0);
    const Kit plants = k.part(n0, v0, n1, v1);
    const Shop nursery{plants, brand("Garden Centre"), l.own(5), l.notices};
    plants.box(3, 1, 5, 7, 1, 5, "green_concrete");
    nursery.till("", 5, 6, 5, 4);
    k.spot("nursery", gate, 0, v0 + 7);
    // The sausage sizzle by the doors: a tent, a barbecue, onions and bread.
    const int s0 = door + 12;
    for (int u = s0; u <= s0 + 6; ++u) {
        for (int v = v0 - 8; v <= v0 - 5; ++v) {
            k.put(u, 4, v, (u - s0) % 2 == 0 ? "red_wool" : "white_wool");
        }
        k.put(u, 1, v0 - 8, u - s0 == 3 ? k.facing("smoker", Side::back, "lit=false") : "smooth_quartz_slab[type=top]");
    }
    k.put(s0 + 3, 4, v0 - 6, "sea_lantern");
    for (const int u : {s0, s0 + 6}) {
        for (const int v : {v0 - 8, v0 - 5}) {
            k.box(u, 1, v, u, 3, v, "iron_bars");
        }
    }
    Shop{k, brand("Sausage Sizzle"), l.own(6), l.notices}.till("", s0 + 2, v0 - 7, s0 + 2, v0 - 9);
    l.pylon(b, 10, 9);
}

// Officeworks, Dan Murphy's, Chemist Warehouse: goods on shelves in a hall.
void shelves_lot(const Lot& l, const Brand& b, std::string_view wall, std::string_view rib, int goods, int more, std::string_view floor) {
    l.ground("light_gray_concrete");
    l.parking(4, 0.5);
    const int v0 = 27, u0 = 2, u1 = l.width - 3, v1 = l.depth - 3, door = l.width / 2;
    l.shed(b, u0, v0, u1, v1, wall, rib, door, 2);
    const Kit room = l.k.part(u0 + 1, v0 + 1, u1 - 1, v1 - 1);
    const int w = room.width(), d = room.depth();
    room.box(0, 0, 0, w - 1, 0, d - 1, floor);
    hang_ceiling(room, 0, 0, w - 1, d - 1, 9, "white_concrete", 5);
    for (int u = 3; u + 1 < w - 3; u += 5) {
        for (const int side : {0, 1}) {
            shelf_run(room, u + side, 10, d - 4, 3, side == 0 ? goods : more, l.own(8));
            room.box(u + side, 4, 10, u + side, 4, d - 4, carpet_like(b.board));
        }
    }
    for (int v = 9; v < d; ++v) {
        for (const int u : {0, w - 1}) {
            for (int h = 1; h <= 3; ++h) {
                room.put(u, h, v, packets(l.seed, h == 2 ? more : goods, v, h));
            }
            room.put(u, 4, v, std::string(b.accent));
        }
    }
    for (int u = 1; u < w - 1; ++u) {
        for (int h = 1; h <= 3; ++h) {
            room.put(u, h, d - 1, packets(l.seed, goods, u, h));
        }
        room.put(u, 4, d - 1, std::string(b.accent));
    }
    const Shop shop = l.shop(room, b);
    for (int u = w / 2 + 5; u + 2 < w - 1; u += 4) {
        room.box(u, 1, 4, u, 1, 6, std::string(b.board));
        room.put(u, 2, 4, "black_stained_glass_pane");
        shop.till("checkout", u + 1, 5, u - 1, 5);
    }
    for (int u = 3; u < w / 2 - 5; u += 4) {
        room.box(u, 1, 5, u + 1, 1, 5, "barrel[facing=up,open=false]");
        room.box(u, 2, 5, u + 1, 2, 5, packets(l.seed, more, u, 0));
    }
    room.spot(std::string(b.name) + " back aisle", w / 2, 0, d - 2);
    l.pylon(b, 10, 8);
}

void servo_lot(const Lot& l, const Brand& b) {
    const Kit& k = l.k;
    l.ground("gray_concrete");
    const int cu = l.width / 2;
    k.box(12, 0, 0, l.width - 13, 0, 1, "grass_block[snowy=false]");
    // The canopy over two rows of pumps.
    const int c0 = 5, c1 = 19, half = 15;
    k.box(cu - half, 6, c0, cu + half, 6, c1, "white_concrete");
    k.ring(cu - half, 6, c0, cu + half, 7, c1, std::string(b.board));
    k.box(cu - half + 1, 7, c0 + 1, cu + half - 1, 7, c1 - 1, "smooth_stone_slab[type=bottom]");
    write(k, cu - width_of(b.letters, Face::small) / 2, 5, c0 - 1, b.letters, Face::small, b.paint);
    k.box(cu - width_of(b.letters, Face::small) / 2 - 1, 5, c0, cu + width_of(b.letters, Face::small) / 2 + 1, 9, c0, std::string(b.board));
    for (const int v : {8, 16}) {
        for (const int u : {cu - 10, cu, cu + 10}) {
            k.box(u - 2, 1, v, u + 2, 1, v, "smooth_stone_slab[type=bottom]");
            k.box(u, 1, v, u, 5, v, "white_concrete");
            for (const int a : {u - 1, u + 1}) {
                k.put(a, 1, v, std::string(b.accent));
                k.put(a, 2, v, "black_concrete");
                k.put(a, 3, v, "smooth_quartz_slab[type=bottom]");
            }
            k.put(u - 2, 6, v, "sea_lantern");
            k.put(u + 2, 6, v, "sea_lantern");
        }
    }
    Rng rng(l.own(2));
    l.car(cu + 3 - 10, 10 + 0, Side::right, rng);
    l.car(cu + 13, 13, Side::right, rng);
    // The shop behind.
    const int v0 = 25, v1 = std::min(l.depth - 2, v0 + 14), u0 = cu - 13, u1 = cu + 13;
    k.ring(u0, 1, v0, u1, 6, v1, "white_concrete");
    k.clear(u0 + 1, 1, v0 + 1, u1 - 1, 6, v1 - 1);
    k.box(u0, 7, v0, u1, 7, v1, "light_gray_concrete");
    k.ring(u0 - 1, 6, v0 - 1, u1 + 1, 7, v1 + 1, std::string(b.board));
    for (int u = u0 + 1; u < u1; ++u) {
        for (int h = 1; h <= 4; ++h) {
            k.put(u, h, v0, u % 5 == 0 ? "white_concrete" : "glass");
        }
        k.put(u, 5, v0 - 1, u % 4 == 0 ? "sea_lantern" : "white_concrete");
    }
    k.clear(cu - 1, 1, v0, cu + 1, 3, v0);
    const Kit room = k.part(u0 + 1, v0 + 1, u1 - 1, v1 - 1);
    fit_small(l.shop(room, b), room.width() / 2, 6);
    k.spot(std::string(b.name) + " door", cu, 0, v0);
    // Ice, gas bottles, air and water, and the board with the prices.
    k.box(u0 + 2, 1, v0 - 1, u0 + 4, 2, v0 - 1, "white_concrete");
    k.put(u0 + 3, 2, v0 - 1, "light_blue_concrete");
    k.box(u1 - 5, 1, v0 - 1, u1 - 3, 1, v0 - 1, "iron_bars");
    k.box(3, 1, 1, 3, 9, 1, "gray_concrete");
    k.box(10, 1, 1, 10, 9, 1, "gray_concrete");
    k.box(3, 4, 1, 10, 15, 1, std::string(b.board));
    write(k, 4, 10, 0, b.letters.substr(0, 2), Face::small, b.paint);
    write(k, 3, 4, 0, "18", Face::small, "lime_concrete");
    k.put(10, 8, 0, "lime_concrete");
}

void drive_through_lot(const Lot& l, const Brand& b) {
    const Kit& k = l.k;
    l.ground("gray_concrete");
    Rng rng(l.own(2));
    const int u0 = 9, u1 = l.width - 10, v0 = 16, v1 = l.depth - 9;
    // Lawns with flowers at the street, bays in front, and the lane that goes round the back.
    k.box(9, 0, 0, l.width - 10, 0, 1, "grass_block[snowy=false]");
    for (int u = 9; u < l.width - 9; ++u) {
        k.put(u, 1, 1, u % 3 == 0 ? "azalea_leaves[persistent=true]" : "red_tulip");
    }
    for (int u = 9; u + 4 < l.width - 9; u += 4) {
        k.box(u, 0, 8, u, 0, 12, "white_concrete");
        if (rng.chance(0.5) && std::abs(u + 2 - l.width / 2) > 3) {
            l.car(u + 1, 12, Side::back, rng);
        }
    }
    k.box(u0 - 1, 0, 13, u1 + 1, 0, v0 - 1, "light_gray_concrete");
    for (int v = 14; v < l.depth - 4; v += 5) {
        k.put(4, 0, v, "yellow_concrete");
        k.put(l.width - 5, 0, v, "yellow_concrete");
    }
    k.box(u0, 0, v0, u1, 0, v1, "smooth_stone");
    k.clear(u0, 1, v0, u1, 9, v1);
    k.ring(u0, 1, v0, u1, 6, v1, b.name == "KFC" ? "white_concrete" : b.name == "McDonald's" ? "brown_terracotta" : "white_concrete");
    k.box(u0, 7, v0, u1, 7, v1, "gray_concrete");
    k.ring(u0 - 1, 6, v0 - 1, u1 + 1, 7, v1 + 1, std::string(b.board));
    k.ring(u0, 8, v0, u1, 8, v1, std::string(b.accent));
    const int cu = l.width / 2, rows = v1 - v0 - 1;
    for (int u = u0 + 2; u < u1 - 1; ++u) {
        for (int h = 1; h <= 4; ++h) {
            k.put(u, h, v0, (u - u0) % 6 == 0 ? std::string(b.board) : "glass");
        }
    }
    for (int v = v0 + 2; v < v0 + rows / 2; ++v) {
        for (const int u : {u0, u1}) {
            k.box(u, 2, v, u, 4, v, v % 5 == 0 ? std::string(b.board) : "glass");
        }
    }
    k.clear(cu - 1, 1, v0, cu + 1, 3, v0);
    // The letters stand on a tower over the doors.
    const int half = width_of(b.letters, Face::small) / 2 + 1;
    k.box(cu - half, 8, v0 - 1, cu + half, 14, v0 - 1, std::string(b.board));
    k.box(cu - half, 8, v0, cu + half, 13, v0, "gray_concrete");
    write(k, cu - half + 1, 9, v0 - 2, b.letters, Face::small, b.paint);
    if (b.name == "McDonald's") {
        // Golden arches on a pole.
        const int at = 14;
        k.box(at, 1, 3, at, 12, 3, "gray_concrete");
        k.box(at - 4, 12, 3, at + 4, 12, 3, "red_concrete");
        static constexpr std::array<std::string_view, 7> kArches{" ## ## ", "#  #  #", "#  #  #", "#  #  #", "#  #  #", "#     #", "#     #"};
        for (int row = 0; row < 7; ++row) {
            for (int c = 0; c < 7; ++c) {
                if (kArches[static_cast<std::size_t>(row)][static_cast<std::size_t>(c)] == '#') {
                    k.put(at - 3 + c, 19 - row, 3, "yellow_concrete");
                }
            }
        }
    } else {
        l.pylon(b, 12, 9);
    }
    const Kit room = k.part(u0 + 1, v0 + 1, u1 - 1, v1 - 1);
    fit_small(l.shop(room, b), room.width() / 2, 6);
    // More tables where the dining room is deeper than the counter needs.
    for (int v = 5; v < room.depth() - 9; v += 4) {
        for (int u = 1; u + 2 < room.width(); u += 5) {
            if (std::abs(u + 1 - room.width() / 2) > 2) {
                room.furnish(u, 1, v, room.stairs("birch", Side::left));
                room.furnish(u + 1, 1, v, "smooth_quartz_slab[type=top]");
                room.furnish(u + 2, 1, v, room.stairs("birch", Side::right));
            }
        }
    }
    k.spot(std::string(b.name) + " door", cu, 0, v0);
    // The window for cars is on the right, where the driver sits; the board with the menu stands behind the kitchen.
    const int hatch = v1 - 4;
    k.clear(u1, 2, hatch, u1, 3, hatch + 1);
    k.put(u1, 1, hatch, "smooth_quartz");
    k.put(u1, 1, hatch + 1, "smooth_quartz");
    k.clear(u1 - 1, 1, hatch, u1 - 1, 3, hatch + 1);
    for (int v = hatch - 2; v <= hatch + 3; ++v) {
        k.put(u1 + 1, 5, v, std::string(b.accent));
        k.put(u1 + 2, 5, v, std::string(b.accent));
    }
    l.shop(k, b).till("drive-through", u1 - 1, hatch, u1 + 2, hatch);
    k.box(cu - 3, 2, l.depth - 2, cu + 3, 4, l.depth - 2, "black_concrete");
    for (int u = cu - 2; u <= cu + 2; u += 2) {
        k.put(u, 3, l.depth - 2, std::string(b.accent));
        k.box(u, 1, l.depth - 2, u, 1, l.depth - 2, "gray_concrete");
    }
    k.put(cu, 5, l.depth - 2, "sea_lantern");
    for (const int u : {2, l.width - 3}) {
        k.lamp(u, l.depth / 2);
    }
}

// Old shops side by side: brick, parapets of different heights, and one verandah over the footpath.
void row_of_shops(const Lot& l, const std::vector<std::string_view>& names, bool tables) {
    const Kit& k = l.k;
    l.ground("smooth_stone");
    constexpr int kPath = 5, kHigh = 7;
    k.box(0, 0, 0, l.width - 1, 0, kPath - 1, "light_gray_concrete");
    const int v0 = kPath, v1 = std::min(l.depth - 1, v0 + 17), count = static_cast<int>(names.size());
    static constexpr std::array kWalls{"bricks", "white_terracotta", "yellow_terracotta", "light_gray_terracotta", "red_terracotta", "cyan_terracotta"};
    int u = 0;
    for (int n = 0; n < count; ++n) {
        const Brand& b = brand(names[static_cast<std::size_t>(n)]);
        const int u1 = (n + 1) * l.width / count - 1, storeys = 1 + static_cast<int>(l.own(4, n) % 2);
        const std::string wall = kWalls[static_cast<std::size_t>(l.own(5, n) % kWalls.size())];
        const int top = storeys == 1 ? kHigh : kHigh + 5;
        k.ring(u, 1, v0, u1, top, v1, wall);
        k.clear(u + 1, 1, v0 + 1, u1 - 1, top - 1, v1 - 1);
        k.box(u + 1, kHigh, v0 + 1, u1 - 1, kHigh, v1 - 1, "spruce_planks");
        k.box(u, top, v0, u1, top, v1, "light_gray_terracotta");
        // The parapet, with a stepped or curved head and a cornice.
        for (int a = u; a <= u1; ++a) {
            const int off = std::abs(2 * a - u - u1), rise = l.own(6, n) % 2 == 0 ? (off < (u1 - u) / 2 ? 2 : 1) : 1 + (off < (u1 - u) / 3 ? 2 : off < 2 * (u1 - u) / 3 ? 1 : 0);
            k.box(a, top, v0, a, top + rise, v0, wall);
            k.put(a, top + rise + 1, v0, "smooth_quartz_slab[type=bottom]");
            k.put(a, top, v0 - 1, k.stairs("smooth_quartz", Side::back, true));
        }
        if (storeys == 2) {
            for (int a = u + 2; a + 1 < u1; a += 4) {
                k.box(a, kHigh + 2, v0, a + 1, kHigh + 3, v0, "light_blue_stained_glass");
                for (int c = a; c <= a + 1; ++c) {
                    k.put(c, kHigh + 1, v0 - 1, k.stairs("smooth_quartz", Side::back, true));
                    k.put(c, kHigh + 4, v0 - 1, "smooth_quartz_slab[type=bottom]");
                }
            }
            k.put((u + u1) / 2, kHigh + 4, (v0 + v1) / 2, "lantern[hanging=true]");
        }
        // The window: tiles below, glass above, and the door set in.
        const int door = l.own(7, n) % 2 == 0 ? u + 2 : u1 - 2;
        for (int a = u + 1; a < u1; ++a) {
            k.put(a, 1, v0, std::string(b.accent));
            k.box(a, 2, v0, a, 3, v0, "glass");
            k.put(a, 4, v0, std::string(b.board));
            k.box(a, 5, v0, a, 6, v0, std::string(b.board));
        }
        k.clear(door, 1, v0, door, 2, v0);
        k.door(door, 1, v0, Side::back, "dark_oak");
        const Kit room = k.part(u + 1, v0 + 1, u1 - 1, v1 - 1);
        fit_small(l.shop(room, b, n), door - u - 1, 6);
        k.spot(std::string(b.name) + " door", door, 0, v0 + 1);
        // The name over the verandah's edge, if it fits; a coloured board if not.
        const int wide = width_of(b.letters, Face::small);
        const int front = 1;
        for (int a = u; a <= u1; ++a) {
            k.put(a, 4, front, std::string(b.board));
            for (int v = front + 1; v < v0; ++v) {
                k.put(a, 4, v, a % 5 == 2 && v == 3 ? "sea_lantern" : a % 2 == 0 ? "light_gray_concrete_slab[type=top]" : "white_concrete_slab[type=top]");
            }
        }
        if (wide + 2 <= u1 - u + 1) {
            k.box(u + 1, 4, front, u1 - 1, 10, front, std::string(b.board));
            write(k, u + (u1 - u + 1 - wide) / 2, 5, front - 1, b.letters, Face::small, b.paint);
        }
        k.box(u, 1, front, u, 3, front, "dark_oak_fence");
        if (n + 1 == count) {
            k.box(u1, 1, front, u1, 3, front, "dark_oak_fence");
        }
        if (tables) {
            for (int a = u + 2; a + 2 < u1; a += 5) {
                if (std::abs(a + 1 - door) > 1) {
                    k.furnish(a, 1, 2, k.stairs("spruce", Side::left));
                    k.furnish(a + 1, 1, 2, "smooth_quartz_slab[type=top]");
                    k.furnish(a + 2, 1, 2, k.stairs("spruce", Side::right));
                }
            }
        } else {
            k.furnish(u1 - 1, 1, 3, n % 2 == 0 ? "potted_fern" : "composter[level=0]");
        }
        u = u1 + 1;
    }
    // A lane and yard behind, with bins.
    if (v1 + 1 < l.depth) {
        k.box(0, 0, v1 + 1, l.width - 1, 0, l.depth - 1, "gray_concrete");
        for (int a = 3; a < l.width - 2; a += 9) {
            k.furnish(a, 1, v1 + 1, "green_concrete");
            k.furnish(a + 1, 1, v1 + 1, "yellow_concrete");
        }
    }
    k.spot("shopping strip footpath", l.width / 2, 0, 3);
}

// A corner pub or a club: two storeys, a bar, a dining room, and a garden with tables behind.
void pub_lot(const Lot& l, const Brand& b) {
    const Kit& k = l.k;
    const bool club = b.trade == Trade::club;
    l.ground("grass_block[snowy=false]");
    const int v0 = club ? 9 : 4, u0 = 1, u1 = l.width - 2, v1 = v0 + 18, cu = l.width / 2;
    k.box(0, 0, 0, l.width - 1, 0, v0 - 1, "light_gray_concrete");
    metro::Shell shell{.wall = l.w.mix({{club ? "bricks" : "yellow_terracotta", 9}, {club ? "granite" : "smooth_sandstone", 1}}),
                       .base = "green_terracotta", .pier = club ? "white_concrete" : "smooth_sandstone", .band = "smooth_quartz", .glass = "glass", .trim = "smooth_quartz", .floor = "spruce_planks",
                       .inner = "white_terracotta", .wood = "dark_oak", .bay = 6, .sill = 1};
    constexpr int kRise = 6;
    metro::storey(k, u0, v0, u1, v1, 0, kRise, shell);
    metro::storey(k, u0, v0, u1, v1, kRise, 5, shell);
    metro::flat_roof(k, u0, v0, u1, v1, kRise + 5, shell);
    metro::ceiling_lights(k, u0, v0, u1, v1, kRise);
    // The verandah upstairs, with iron lace along its edge.
    for (int u = u0; u <= u1; ++u) {
        for (int v = v0 - 3; v < v0; ++v) {
            k.put(u, kRise - 1, v, u % 6 == 3 && v == v0 - 2 ? "sea_lantern" : "spruce_slab[type=top]");
        }
        k.put(u, kRise, v0 - 3, "iron_bars");
        k.put(u, kRise - 2, v0 - 3, u % 6 == 1 ? "dark_oak_fence" : "air");
        if ((u - u0) % 6 == 0) {
            k.box(u, 1, v0 - 3, u, kRise - 2, v0 - 3, "dark_oak_fence");
        }
    }
    board(k, cu, kRise + 6, v0 - 1, b.letters, Face::small, b.board, b.paint, 2);
    for (const int u : {cu - 1, cu + 1}) {
        k.clear(u, 1, v0, u, 2, v0);
    }
    k.box(cu - 2, 1, v0, cu + 2, 3, v0, "smooth_quartz");
    k.clear(cu, 1, v0 - 1, cu, 2, v0);
    k.door(cu, 1, v0, Side::back, "dark_oak");
    // The bar along the left, tables on the right.
    const int bar = v0 + 13;
    k.box(u0 + 2, 1, bar, cu + 2, 1, bar, "dark_oak_planks");
    for (int u = u0 + 2; u <= cu + 2; ++u) {
        if (u % 4 == 1) {
            k.put(u, 2, bar, "brewing_stand[has_bottle_0=false,has_bottle_1=false,has_bottle_2=false]");  // beer taps
        }
        k.put(u, 1, v1 - 1, "barrel[facing=up,open=false]");
        k.put(u, 2, v1 - 1, u % 2 == 0 ? "light_blue_stained_glass" : "glass");
        k.put(u, 3, v1 - 1, packets(l.seed, 9, u, 3));
        if (u % 2 == 0 && u > u0 + 2) {
            k.furnish(u, 1, bar - 1, "spruce_fence");
            k.furnish(u, 2, bar - 1, "red_carpet");
        }
    }
    k.clear(u0 + 7, 1, bar - 1, u0 + 7, 2, bar - 1);
    l.shop(k, b).till("bar", u0 + 7, bar + 1, u0 + 7, bar - 1);
    for (int v = v0 + 3; v < bar - 2; v += 4) {
        for (int u = u0 + 3; u + 2 < u1 - 1; u += 5) {
            if (std::abs(u + 1 - cu) > 2) {
                k.furnish(u, 1, v, k.stairs("dark_oak", Side::left));
                k.furnish(u + 1, 1, v, "dark_oak_slab[type=top]");
                k.furnish(u + 2, 1, v, k.stairs("dark_oak", Side::right));
            }
        }
    }
    k.box(u1 - 1, 1, v0 + 4, u1 - 1, 5, v0 + 6, "bricks");
    k.put(u1 - 2, 1, v0 + 5, "campfire[facing=north,lit=true,signal_fire=false,waterlogged=false]");
    // Stairs up along the back wall, and rooms above.
    const std::array rises{kRise};
    const int stair = u1 - Kit::stairwell_length(rises);
    k.stairwell(stair, 0, v1 - 4, rises, k.id("white_terracotta"), "spruce", false);
    k.clear(stair + 1, kRise + 1, v1 - 4, stair + 1, kRise + 2, v1 - 4);
    for (int u = u0 + 3; u + 3 < stair - 2; u += 7) {
        k.bed(u, kRise + 1, v1 - 3, Side::back, club ? "blue" : "green");
        k.furnish(u + 1, kRise + 1, v1 - 2, "spruce_planks");
        k.furnish(u + 1, kRise + 2, v1 - 2, "lantern[hanging=false]");
        k.box(u + 4, kRise + 1, v1 - 6, u + 4, kRise + 4, v1 - 1, "white_terracotta");
    }
    k.spot(std::string(b.name) + " upstairs", cu, kRise, v0 + 4);
    k.spot(std::string(b.name) + " door", cu, 0, v0 + 1);
    // Out to the garden: tables, umbrellas, strings of lamps and a fence.
    const int way = stair - 2;
    k.clear(way, 1, v1, way, 2, v1);
    k.door(way, 1, v1, Side::front, "dark_oak");
    k.box(way, 0, v1 + 1, way, 0, v1 + 1, "stone_bricks");
    if (l.depth - v1 > 6) {
        k.ring(0, 1, v1 + 1, l.width - 1, 1, l.depth - 1, "spruce_fence");
        k.clear(1, 1, v1 + 1, l.width - 2, 1, v1 + 1);
        k.box(1, 0, v1 + 2, l.width - 2, 0, l.depth - 2, "packed_mud");
        static constexpr std::array kShades{"red", "green", "white", "blue"};
        for (int v = v1 + 5; v + 2 < l.depth - 1; v += 7) {
            for (int u = 5; u + 2 < l.width - 2; u += 8) {
                k.box(u, 1, v, u, 3, v, "spruce_fence");
                const std::string cloth = std::string(kShades[l.own(8, u, v) % kShades.size()]);
                k.box(u - 1, 4, v - 1, u + 1, 4, v + 1, cloth + "_wool_slab[type=bottom]");
                k.put(u, 4, v, "sea_lantern");
                k.furnish(u - 1, 1, v, "spruce_slab[type=top]");
                k.furnish(u + 1, 1, v, "spruce_slab[type=top]");
                k.furnish(u - 1, 1, v - 2, k.stairs("spruce", Side::front));
                k.furnish(u + 1, 1, v - 2, k.stairs("spruce", Side::front));
                k.furnish(u - 1, 1, v + 2, k.stairs("spruce", Side::back));
                k.furnish(u + 1, 1, v + 2, k.stairs("spruce", Side::back));
            }
        }
        k.spot("beer garden", way, 0, v1 + 2);
    }
    if (club) {
        // The flagpole and a garden of red poppies in front.
        k.box(4, 1, 4, 4, 12, 4, "iron_bars");
        for (int u = 5; u <= 9; ++u) {
            for (int h = 9; h <= 11; ++h) {
                k.put(u, h, 4, u <= 6 && h >= 10 ? "red_wool" : (u * 3 + h) % 5 == 0 ? "white_wool" : "blue_wool");
            }
        }
        for (int u = l.width - 12; u < l.width - 2; ++u) {
            for (int v = 2; v <= 4; ++v) {
                k.put(u, 0, v, "grass_block[snowy=false]");
                k.put(u, 1, v, (u + v) % 2 == 0 ? "poppy" : "short_grass");
            }
        }
    }
}

}  // namespace

LotSize size_of(LotKind kind) {
    switch (kind) {
        case LotKind::supermarket: return {46, 66};
        case LotKind::hardware: return {82, 72};
        case LotKind::office_goods: return {72, 56};
        case LotKind::bottle_shop: return {56, 54};
        case LotKind::chemist: return {48, 52};
        case LotKind::servo: return {40, 41};
        case LotKind::drive_through: return {60, 44};
        case LotKind::strip: return {60, 24};
        case LotKind::cafes: return {30, 24};
        case LotKind::fish_and_chips: return {14, 23};
        case LotKind::milk_bar: return {14, 23};
        case LotKind::op_shop: return {16, 23};
        case LotKind::pub: return {34, 38};
        case LotKind::club: return {36, 44};
    }
    return {};
}

void build_lot(World& world, const metro::Plot& plot, int ground, LotKind kind, std::uint64_t seed, std::string_view name, Report* report) {
    const Kit kit(world, plot, ground, report == nullptr ? nullptr : &report->spots);
    const Lot l{world, kit, seed, report == nullptr ? nullptr : &report->notices, kit.width(), kit.depth()};
    switch (kind) {
        case LotKind::supermarket: supermarket_lot(l, pick(name, seed, {"Coles", "Woolworths", "ALDI"})); break;
        case LotKind::hardware: hardware_lot(l); break;
        case LotKind::office_goods: shelves_lot(l, brand("Officeworks"), "white_concrete", "blue_concrete", 6, 11, "light_gray_concrete"); break;
        case LotKind::bottle_shop: shelves_lot(l, brand("Dan Murphy's"), "bricks", "green_terracotta", 9, 3, "spruce_planks"); break;
        case LotKind::chemist: shelves_lot(l, brand("Chemist Warehouse"), "yellow_concrete", "blue_concrete", 10, 5, "white_concrete"); break;
        case LotKind::servo: servo_lot(l, pick(name, seed, {"Ampol", "BP"})); break;
        case LotKind::drive_through: drive_through_lot(l, pick(name, seed, {"McDonald's", "KFC", "Hungry Jack's"})); break;
        case LotKind::strip: {
            static constexpr std::array<std::string_view, 12> kNames{"Bakers Delight", "Tasman Butchers", "Newsagency", "Fish and Chips", "Milk Bar", "Just Cuts", "Green Grocer", "Australia Post", "Vinnies", "ANZ", "BWS", "Coffee Club"};
            std::vector<std::string_view> names;
            const int count = std::max(2, l.width / 15);
            for (int n = 0; n < count; ++n) {
                names.push_back(kNames[(static_cast<std::size_t>(seed % kNames.size()) + static_cast<std::size_t>(n) * 5) % kNames.size()]);
            }
            row_of_shops(l, names, false);
            break;
        }
        case LotKind::cafes: {
            static constexpr std::array<std::string_view, 5> kNames{"Coffee Club", "La Porchetta", "Sushi Hub", "Noodle Box", "Donut King"};
            std::vector<std::string_view> names;
            for (int n = 0; n < std::max(1, l.width / 15); ++n) {
                names.push_back(kNames[(static_cast<std::size_t>(seed % kNames.size()) + static_cast<std::size_t>(n)) % kNames.size()]);
            }
            row_of_shops(l, names, true);
            break;
        }
        case LotKind::fish_and_chips: row_of_shops(l, {"Fish and Chips"}, true); break;
        case LotKind::milk_bar: row_of_shops(l, {"Milk Bar"}, false); break;
        case LotKind::op_shop: row_of_shops(l, {pick(name, seed, {"Vinnies", "Salvos"}).name}, false); break;
        case LotKind::pub: pub_lot(l, brand("Pub")); break;
        case LotKind::club: pub_lot(l, brand("RSL")); break;
    }
}

}  // namespace shops

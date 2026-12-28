// The inside of a supermarket: fruit and vegetables by the way in, cold goods along the walls, numbered aisles between,
// tills across the front and a store room behind.
#include <algorithm>
#include <array>
#include <cstdlib>
#include <string>

#include "shops/fittings.hpp"
#include "shops/letters.hpp"

namespace shops {

namespace {

constexpr int kAislesFrom = 12;  // rows from the front to the first shelf
constexpr int kStep = 5;         // two blocks of shelves and three to walk in
constexpr int kWords = 4;        // height of the lowest row of the words on the walls

// Open chillers along a wall: two rows of goods under a strip of light. `out` points into the shop.
void chiller(const Kit& k, int u0, int v0, int u1, int v1, Side out, int kind, std::uint64_t seed) {
    for (int v = v0; v <= v1; ++v) {
        for (int u = u0; u <= u1; ++u) {
            const int along = du(out) == 0 ? u : v;
            k.put(u, 1, v, packets(seed, kind, along, 1));
            k.put(u, 2, v, packets(seed, kind, along, 2));
            k.put(u, 3, v, "sea_lantern");
            k.put(u + du(out), 3, v + dv(out), "smooth_quartz_slab[type=top]");
        }
    }
}

// Upright freezers with glass doors.
void freezer(const Kit& k, int u0, int v0, int u1, int v1, Side out, std::uint64_t seed) {
    for (int v = v0; v <= v1; ++v) {
        for (int u = u0; u <= u1; ++u) {
            const int along = du(out) == 0 ? u : v;
            for (int h = 1; h <= 2; ++h) {
                k.put(u, h, v, packets(seed, 14, along, h));
                k.put(u + du(out), h, v + dv(out), along % 4 == 0 ? "light_gray_concrete" : "light_blue_stained_glass");
            }
            k.put(u, 3, v, "sea_lantern");
            k.put(u + du(out), 3, v + dv(out), "light_gray_concrete");
        }
    }
}

}  // namespace

void fit_supermarket(const Shop& shop, const SupermarketPlan& plan) {
    const Kit& k = shop.room;
    const Brand& b = shop.brand;
    const int w = k.width(), d = k.depth(), e = plan.stock > 0 ? d - plan.stock - 1 : d;
    const std::uint64_t seed = shop.seed;
    const std::string board(b.board), paint(b.paint), carpet = carpet_like(b.board);
    const int high = plan.high;

    k.box(0, 0, 0, w - 1, 0, d - 1, "smooth_quartz");
    for (int v = 0; v < e; v += 4) {
        k.box(0, 0, v, w - 1, 0, v, "white_concrete");
    }
    if (plan.ceiling) {
        hang_ceiling(k, 0, 0, w - 1, e - 1, high, "white_concrete", 5);
    }

    const bool fresh = !plan.special_buys;
    const int produce = fresh ? std::min(15, w / 3) : 0;  // how far the greens reach from the left
    const int first = fresh ? produce + 3 : 6;
    const int right = w - 6;                              // shelves end here; then a walk, and the freezers

    // Trolleys and baskets on both sides of the way in.
    trolleys(k, 0, 1, 6, Side::back);
    for (int i = 0; i < 2; ++i) {
        k.furnish(plan.door1 + 2 + i, 1, 1, board);
        k.furnish(plan.door1 + 2 + i, 2, 1, carpet);
    }

    // Fruit and vegetables: sloping stands in rows, on a wooden floor, with the greens along the wall.
    if (fresh) {
        k.box(1, 0, 8, produce, 0, e - 9, "birch_planks");
        for (int v = 9; v + 4 < e - 6; v += 6) {
            fruit_stand(k, 3, v, produce - 2, seed, Side::front);
            fruit_stand(k, 3, v + 2, produce - 2, seed + 1, Side::back);
        }
        for (int v = 9; v < e - 7; ++v) {
            k.put(0, 1, v, v % 3 == 0 ? "moss_block" : v % 3 == 1 ? "lime_wool" : "green_wool");
            k.put(0, 2, v, v % 3 == 0 ? "lime_wool" : v % 3 == 1 ? "green_wool" : "orange_wool");
            k.put(0, 3, v, "sea_lantern");
        }
        const Kit wall = k.part(0, 0, w - 1, e - 1, 3);  // the left wall, seen from the right
        const int wide = width_of("FRESH", Face::small);
        write(wall, 8 + (e - 16 - wide) / 2, kWords, wall.depth() - 1, "FRESH", Face::small, "green_concrete");
    }

    // Aisles.
    int aisle = 0;
    const int shelf_end = e - 7;
    for (int u = first; u + 1 <= right; u += kStep) {
        const int kind = (u - first) / kStep;
        for (const int side : {0, 1}) {
            shelf_run(k, u + side, kAislesFrom + 1, shelf_end - 1, 3, fresh ? kind + side : kind + side + 2, seed);
            // The ends carry what is on special, piled up under a yellow ticket.
            for (const int v : {kAislesFrom, shelf_end}) {
                const std::string_view offer = packets(seed + 7, kind + 2, v, 0);
                k.put(u + side, 1, v, offer);
                k.put(u + side, 2, v, offer);
                k.put(u + side, 3, v, side == 0 ? "yellow_concrete" : board);
            }
            for (int v = kAislesFrom + 1; v < shelf_end; ++v) {
                k.put(u + side, 4, v, side == 0 ? "white_carpet" : carpet);
            }
        }
        shop.notice(u, 3, kAislesFrom - 1, Side::front, "On special");
        if (u + 1 + kStep <= right + 1) {
            // The aisle's number hangs over its near end.
            ++aisle;
            const int middle = u + 3;
            k.box(middle - 2, kWords, kAislesFrom, middle + 2, high - 1, kAislesFrom, board);
            write(k, middle - 1, kWords, kAislesFrom - 1, std::to_string(aisle % 10), Face::small, paint);
        }
    }
    if (plan.special_buys) {
        // Bins of whatever came in this week, down the middle of the front.
        for (int u = 6; u < w - 14; u += 4) {
            for (int a = 0; a < 2; ++a) {
                k.put(u + a, 1, 9, "barrel[facing=up,open=false]");
                k.put(u + a, 2, 9, packets(seed, 11 + u % 5, a, 1));
            }
        }
    }

    // Along the back: bakery, deli, meat and milk; freezers down the right side.
    const int back = e - 1;
    k.box(0, 1, back, w - 1, high - 1, back, "white_concrete");
    const auto label = [&](int u0, int u1, std::string_view words, std::string_view colour) {
        const int wide = width_of(words, Face::small);
        if (u1 - u0 + 1 >= wide) {
            write(k, u0 + (u1 - u0 + 1 - wide) / 2, kWords, back, words, Face::small, colour);
        }
    };
    const auto counter = [&](int u0, int u1, int goods, std::string_view what) {
        const int row = back - 3, open = u0 + (u1 - u0) / 2;
        for (int u = u0; u < u1; ++u) {  // the last one is the staff's way in
            k.put(u, 1, row, u % 3 == 0 ? std::string_view("smooth_quartz") : packets(seed, goods, u, 1));
            if (u != open) {
                k.put(u, 2, row, "glass_pane");
            }
        }
        shop.till(what, open, row + 1, open, row - 1);
    };
    int from = 0;
    if (plan.bakery) {
        const int to = std::min(from + 23, w - 1);
        k.box(from, 1, back, to, 3, back, "bricks");
        for (int u = from + 1; u < to; u += 3) {
            k.put(u, 1, back, k.facing("smoker", Side::front, "lit=false"));
            k.put(u, 2, back, k.facing("furnace", Side::front, "lit=false"));
            k.put(u + 1, 1, back, "hay_block[axis=y]");
            k.put(u + 1, 2, back, "honeycomb_block");
        }
        counter(from, to, 0, "bakery");
        label(from, to, "BAKERY", "orange_terracotta");
        from = to + 2;
    }
    if (plan.deli) {
        const int to = from + 15;
        for (int u = from; u < to; ++u) {
            k.put(u, 1, back, u % 2 == 0 ? "smooth_quartz" : "barrel[facing=up,open=false]");
            k.put(u, 2, back, packets(seed, 13, u, 5));
        }
        counter(from, to, 13, "deli");
        label(from, to, "DELI", "red_concrete");
        from = to + 2;
    }
    // The way to the store room, then meat and milk share what is left.
    const int stock_door = std::max(from, 1), cold_end = w - 3;
    from = stock_door + 3;
    const int split = from + (cold_end - from) / 2;
    if (cold_end - from >= 34) {
        chiller(k, from, back, split - 1, back, Side::front, 13, seed);
        chiller(k, split, back, cold_end, back, Side::front, 12, seed);
        label(from, split - 1, "MEAT", "red_concrete");
        label(split, cold_end, "MILK", "blue_concrete");
    } else {
        chiller(k, from, back, cold_end, back, Side::front, 12, seed);
        label(from, cold_end, cold_end - from > 13 ? "MILK" : "", "blue_concrete");
    }
    freezer(k, w - 1, 10, w - 1, back - 3, Side::left, seed);

    // Tills. Customers go past on the left of each, with the cashier on the other side.
    const int self = w >= 40 ? w - 13 : w;
    for (int u = std::max(first, plan.door1 + 6); u + 3 < std::min(self, w - 3); u += 4) {
        k.box(u, 1, 4, u, 1, 6, "polished_blackstone");
        k.put(u, 2, 6, "gray_carpet");
        k.put(u, 1, 3, board);
        k.put(u, 2, 3, "black_stained_glass_pane");
        k.put(u + 1, 1, 6, board);
        k.box(u, high - 2, 3, u, high - 1, 3, "iron_bars");
        k.put(u, high - 3, 3, "verdant_froglight");
        shop.till("checkout", u + 1, 5, u - 1, 5);
    }
    if (self < w) {
        for (const int v : {3, 6}) {
            for (int u = self + 1; u <= w - 4; u += 2) {
                k.put(u, 1, v, "white_concrete");
                k.put(u, 2, v, "light_blue_stained_glass_pane");
                k.put(u + 1, 1, v, "light_gray_concrete_slab[type=bottom]");
            }
        }
        k.put(self - 1, 1, 8, board);  // one person watches over them all
        shop.till("self-checkout", self, 8, self + 4, 5);
        shop.notice(self + 2, 3, 2, Side::front, "Self-checkout");
    }

    // The store room: pallets, and a way out to the dock.
    if (plan.stock > 0) {
        k.box(0, 1, e, w - 1, high, e, "light_gray_concrete");
        for (const int v : {back, e}) {
            k.clear(stock_door, 1, v, stock_door + 1, 2, v);
        }
        k.box(0, 0, e + 1, w - 1, 0, d - 1, "smooth_stone");
        for (int u = 1; u < w - 2; u += 4) {
            const int tall = 1 + static_cast<int>(hash_at(seed, u, 3, 0) % 3);
            for (int h = 1; h <= tall && std::abs(u + 1 - w / 2) > 3; ++h) {  // free before the door to the dock
                k.box(u, h, d - 2, u + 2, h, d - 1, h % 2 == 1 ? "barrel[facing=up,open=false]" : packets(seed, u, u, h));
            }
        }
        for (int u = 3; u < w; u += 7) {
            k.put(u, high, e + 2, "sea_lantern");
        }
        k.spot(std::string(b.name) + " store room", stock_door, 0, e + 1);
    }
    k.spot(std::string(b.name) + " fresh food", fresh ? produce : 3, 0, 8);
    k.spot(std::string(b.name) + " last aisle", right + 2, 0, e - 8);
    k.spot(std::string(b.name) + " back wall", cold_end - 2, 0, e - 5);
}

}  // namespace shops

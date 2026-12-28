// The inside of small shops, one layout for each way of selling: food over a counter, goods on shelves, clothes on rails,
// jewels under glass, or a desk to sit at.
#include <algorithm>
#include <array>
#include <cstdlib>
#include <string>

#include "shops/fittings.hpp"

namespace shops {

namespace {

struct Small {
    const Shop& shop;
    const Kit& k;
    const Brand& b;
    int w, d, door, high;
    std::uint64_t seed;

    void floor(std::string_view what) const { k.box(0, 0, 0, w - 1, 0, d - 1, what); }
    void back_wall(std::string_view what) const { k.box(0, 1, d - 1, w - 1, high - 1, d - 1, what); }

    // A counter with a till near the back, and room behind it for whoever serves.
    void till_at_back(std::string_view what, std::string_view top) const {
        const int row = d - 4, from = 2, to = w - 2;
        for (int u = from; u < to; ++u) {
            k.put(u, 1, row, top);
        }
        const int at = (from + to) / 2;
        k.put(at + 1, 2, row, "black_stained_glass_pane");
        shop.till(what, at, row + 1, at, row - 1);
    }

    // Food: glass cases across the shop, a kitchen and a menu behind, tables in front if there is room.
    void food() const {
        const int row = std::max(3, d - 6), at = std::clamp(door, 1, w - 3);
        const Trade t = b.trade;
        floor(t == Trade::sushi ? "smooth_stone" : t == Trade::coffee || t == Trade::bakery ? "birch_planks" : "white_concrete");
        k.box(0, 0, row, w - 1, 0, d - 1, "polished_andesite");
        back_wall(t == Trade::coffee || t == Trade::bakery ? "bricks" : t == Trade::sushi ? "dark_oak_planks" : "white_concrete");
        const int goods = t == Trade::bakery || t == Trade::doughnuts ? 0 : t == Trade::butcher || t == Trade::kebab || t == Trade::chicken ? 13 : t == Trade::juice ? 4 : t == Trade::sushi ? 13 : 1;
        for (int u = 0; u < w - 1; ++u) {
            const bool gap = u == at || u == at + 1;
            k.put(u, 1, row, u % 3 == 1 ? std::string_view(b.accent) : gap ? std::string_view("smooth_quartz") : packets(seed, goods, u, 1));
            if (!gap) {
                k.put(u, 2, row, "glass");
            }
        }
        k.put(at + 1, 2, row, "black_stained_glass_pane");
        shop.till("", at, row + 1, at, row - 1);
        if (w > 14) {
            const int second = at < w / 2 ? w - 5 : 3;
            k.put(second, 2, row, air);
            shop.till("", second, row + 1, second, row - 1);
        }
        // The kitchen along the back wall.
        static constexpr std::array kKitchen{"smooth_quartz", "smoker", "cauldron", "smooth_quartz", "blast_furnace", "barrel[facing=up,open=false]"};
        for (int u = 0; u < w; ++u) {
            const std::string_view thing = kKitchen[hash_at(seed, u, 5, 0) % kKitchen.size()];
            k.put(u, 1, d - 2, thing == "smoker" || thing == "blast_furnace" ? k.facing(thing, Side::front, "lit=false") : std::string(thing));
            // Menu boards with prices.
            const bool frame = u % 5 == 4;
            k.put(u, 3, d - 1, frame ? std::string_view(b.accent) : std::string_view("black_concrete"));
            k.put(u, 4, d - 1, frame ? std::string_view(b.accent) : hash_at(seed, u, 4, 0) % 3 == 0 ? std::string_view("white_concrete") : std::string_view("black_concrete"));
        }
        if (t == Trade::kebab) {
            for (const int u : {2, w - 3}) {  // meat turning on spits
                k.put(u, 1, d - 2, "polished_andesite");
                k.box(u, 2, d - 2, u, 3, d - 2, "brown_terracotta");
            }
        }
        if (t == Trade::coffee) {
            k.put(at + 2, 2, row, "brewing_stand[has_bottle_0=false,has_bottle_1=false,has_bottle_2=false]");  // the espresso machine
        }
        for (int u = 1; u + 2 < w && row >= 6; u += 4) {
            if (std::abs(u + 1 - door) > 2 && std::abs(u + 1 - at) > 2) {
                k.furnish(u, 1, 2, k.stairs("spruce", Side::left));
                k.furnish(u + 1, 1, 2, "spruce_fence");
                k.furnish(u + 1, 2, 2, carpet_like(b.accent));
                k.furnish(u + 2, 1, 2, k.stairs("spruce", Side::right));
            }
        }
    }

    // Goods on shelves: along both walls, and rows down the middle.
    void shelves(int kind, int second, std::string_view ground, std::string_view wall) const {
        floor(ground);
        back_wall(wall);
        for (int v = 2; v < d - 4; ++v) {
            for (const int u : {0, w - 1}) {
                for (int h = 1; h <= 3; ++h) {
                    k.put(u, h, v, packets(seed, u == 0 ? kind : second, v, h));
                }
                k.put(u, 4, v, b.accent);
            }
        }
        for (int u = 0; u < w; ++u) {
            for (int h = 2; h <= 3; ++h) {
                k.put(u, h, d - 1, packets(seed, kind, u, h));
            }
        }
        for (int u = 3; u + 1 < w - 2; u += 4) {
            if (u == door || u + 1 == door) {
                continue;
            }
            for (int v = 2; v < d - 6; ++v) {
                k.put(u, 1, v, packets(seed, second, v, 1));
                k.put(u, 2, v, packets(seed, kind, v, 2));
                k.put(u + 1, 1, v, packets(seed, kind, v, 1));
                k.put(u + 1, 2, v, packets(seed, second, v, 2));
            }
        }
        till_at_back("", b.board);
    }

    void fruit() const {
        floor("birch_planks");
        back_wall("green_terracotta");
        for (int v = 2; v + 1 < d - 5; v += 5) {
            if (door > 4) {
                fruit_stand(k, 1, v, door - 2, seed, Side::front);
            }
            if (door < w - 5) {
                fruit_stand(k, door + 2, v, w - 2, seed + 3, Side::front);
            }
        }
        for (int u = 0; u < w; ++u) {
            k.put(u, 2, d - 1, u % 2 == 0 ? "melon" : "pumpkin");
            k.put(u, 3, d - 1, packets(seed, 4, u, 3));
        }
        till_at_back("", "spruce_planks");
    }

    void clothes() const {
        static constexpr std::array kCloth{"light_gray_wool", "blue_wool", "white_wool", "pink_wool", "brown_wool", "gray_wool", "black_wool", "red_wool", "light_blue_wool", "green_wool"};
        floor("birch_planks");
        back_wall("white_concrete");
        const std::string along = k.axis("iron_chain", Side::back), across_ = k.axis("iron_chain", Side::right);
        for (int v = 2; v < d - 5; ++v) {
            for (const int u : {0, w - 1}) {
                k.put(u, 1, v, kCloth[hash_at(seed, u, 1, v / 2) % kCloth.size()]);
                k.put(u, 2, v, along);
                k.put(u, 3, v, v % 3 == 0 ? "smooth_quartz_slab[type=bottom]" : std::string(kCloth[hash_at(seed, u, 3, v / 2) % kCloth.size()]));
            }
        }
        for (int v = 3; v < d - 5; v += 3) {
            for (int u = 3; u < w - 3; ++u) {
                if (std::abs(u - door) > 1 && u % 7 != 0) {
                    k.furnish(u, 1, v, kCloth[hash_at(seed, u / 2, 5, v) % kCloth.size()]);
                    k.furnish(u, 2, v, across_);
                }
            }
        }
        for (const int u : {1, w - 2}) {  // dummies in the window
            if (std::abs(u - door) > 1) {
                k.put(u, 1, 0, kCloth[hash_at(seed, u, 8, 0) % kCloth.size()]);
                k.put(u, 2, 0, b.accent);
                k.put(u, 3, 0, k.id("skeleton_skull[rotation=0,powered=false]"));
            }
        }
        till_at_back("", "birch_planks");
        // Changing rooms with curtains in the far corner.
        k.box(w - 1, 1, d - 3, w - 1, 3, d - 2, b.accent);
    }

    void shoes() const {
        floor("light_gray_concrete");
        back_wall("white_concrete");
        for (int v = 1; v < d - 4; ++v) {
            for (const int u : {0, w - 1}) {
                k.put(u, 1, v, "white_concrete");
                k.put(u, 2, v, packets(seed, 15, v, u));
                k.put(u, 3, v, "smooth_quartz_slab[type=top]");
                k.put(u, 4, v, packets(seed, 1, v, u));
            }
        }
        for (int v = 3; v < d - 5; v += 3) {
            for (int u = 3; u < w - 3; ++u) {
                if (std::abs(u - door) > 1) {
                    k.furnish(u, 1, v, k.stairs("red_wool", v % 2 == 0 ? Side::back : Side::front));
                }
            }
        }
        till_at_back("", b.board);
    }

    void jewels() const {
        floor("black_concrete");
        k.box(1, 0, 1, w - 2, 0, d - 2, "polished_blackstone");
        back_wall("dark_oak_planks");
        static constexpr std::array kGems{"amethyst_cluster[facing=up,waterlogged=false]", "gold_block", "small_amethyst_bud[facing=up,waterlogged=false]", "yellow_candle[candles=2,lit=false,waterlogged=false]", "diamond_block"};
        for (int v = 2; v < d - 4; ++v) {
            for (const int u : {1, w - 2}) {
                k.put(u, 1, v, v % 2 == 0 ? "dark_oak_planks" : "sea_lantern");
                k.put(u, 2, v, v % 2 == 0 ? std::string_view("glass") : kGems[hash_at(seed, u, 2, v) % kGems.size()]);
            }
        }
        for (int u = 4; u < w - 4; ++u) {
            if (std::abs(u - door) > 1 && d > 9) {
                k.put(u, 1, 4, u % 2 == 0 ? "sea_lantern" : "dark_oak_planks");
                k.put(u, 2, 4, u % 2 == 0 ? kGems[hash_at(seed, u, 2, 4) % kGems.size()] : std::string_view("glass"));
            }
        }
        for (int u = 1; u < w - 1; u += 3) {
            k.put(u, 3, d - 1, "gold_block");
            k.put(u + 1, 3, d - 1, "sea_lantern");
        }
        till_at_back("", "dark_oak_planks");
    }

    // Banks, the post office, telephones, glasses: a counter and places to sit and talk.
    void service() const {
        floor(b.trade == Trade::bank ? "light_gray_concrete" : "smooth_stone");
        k.box(1, 0, 1, w - 2, 0, d - 5, b.trade == Trade::bank ? "blue_terracotta" : "light_gray_concrete");
        back_wall(b.board);
        const int row = d - 4;
        for (int u = 1; u < w - 1; ++u) {
            k.put(u, 1, row, u % 4 == 0 ? std::string_view(b.accent) : std::string_view("smooth_quartz"));
            if (b.trade == Trade::bank && u % 4 != 2) {
                k.put(u, 2, row, "glass_pane");
            }
        }
        for (int u = 2; u < w - 2; u += 4) {
            shop.till("", u, row + 1, u, row - 1);
        }
        for (int v = 2; v < row - 1; ++v) {
            if (b.trade == Trade::post_office) {
                k.put(0, 1, v, "barrel[facing=up,open=false]");
                k.put(0, 2, v, v % 2 == 0 ? "barrel[facing=up,open=false]" : "brown_wool");
                k.put(w - 1, 1, v, packets(seed, 10, v, 1));
                k.put(w - 1, 2, v, packets(seed, 6, v, 2));
            } else if (b.trade == Trade::optometrist) {
                // Frames on lit white walls.
                for (const int u : {0, w - 1}) {
                    k.put(u, 1, v, "white_concrete");
                    k.put(u, 2, v, v % 2 == 0 ? "tinted_glass" : "sea_lantern");
                    k.put(u, 3, v, v % 2 == 0 ? "white_concrete" : "tinted_glass");
                }
            } else if (b.trade == Trade::phones) {
                for (const int u : {0, w - 1}) {
                    k.put(u, 1, v, "white_concrete");
                    k.put(u, 2, v, v % 3 == 0 ? std::string_view(b.accent) : v % 3 == 1 ? std::string_view("black_concrete") : std::string_view("light_blue_concrete"));
                }
            } else {
                // Cash machines on one side, a desk on the other.
                k.put(0, 1, v, "gray_concrete");
                k.put(0, 2, v, v % 2 == 0 ? "light_blue_stained_glass" : "gray_concrete");
                k.put(0, 3, v, b.accent);
            }
        }
        for (int u = 3; u + 2 < w - 2; u += 5) {
            if (std::abs(u + 1 - door) <= 2) {
                continue;
            }
            k.furnish(u, 1, 3, "birch_planks");
            k.furnish(u + 1, 1, 3, "birch_planks");
            if (b.trade == Trade::phones) {
                k.furnish(u, 2, 3, "heavy_weighted_pressure_plate[power=0]");
                k.furnish(u + 1, 2, 3, "light_weighted_pressure_plate[power=0]");
            } else {
                k.furnish(u, 2, 3, "light_blue_stained_glass_pane");
                k.furnish(u, 1, 5 < row - 1 ? 5 : 2, k.stairs("gray_wool", Side::back));
            }
        }
    }

    void hair() const {
        floor("white_concrete");
        back_wall("light_gray_concrete");
        for (int v = 2; v < d - 4; v += 2) {
            for (const bool left : {true, false}) {
                const int u = left ? 0 : w - 1, in = left ? 1 : -1;
                k.put(u, 1, v, "smooth_quartz");
                k.box(u, 2, v, u, 3, v, "light_blue_stained_glass");  // a mirror
                k.put(u, 1, v + 1, b.accent);
                k.put(u, 2, v + 1, "white_concrete");
                k.put(u, 3, v + 1, "sea_lantern");
                k.put(u + 2 * in, 1, v, k.stairs("black_concrete", left ? Side::right : Side::left));
            }
            if (v == 2) {
                k.spot(std::string("work: ") + std::string(b.name) + " chair", 1, 0, v + 1);
                k.spot(std::string("queue: ") + std::string(b.name) + " chair", 3, 0, v + 1);
            }
        }
        for (int u = 2; u < w - 2; u += 2) {
            k.put(u, 1, d - 2, "cauldron");  // for washing
        }
        till_at_back("", b.board);
    }
};

}  // namespace

void fit_small(const Shop& shop, int door, int high) {
    const Kit& k = shop.room;
    const Small s{shop, k, shop.brand, k.width(), k.depth(), door, high, shop.seed};
    hang_ceiling(k, 0, 0, s.w - 1, s.d - 1, high, "white_concrete", 4);
    using enum Trade;
    switch (shop.brand.trade) {
        case bakery: case butcher: case sushi: case kebab: case coffee: case juice: case doughnuts: case burgers: case chicken: case noodles: case pizza: case fish_and_chips: case sausages: case cinema:
            s.food();
            break;
        case greengrocer: s.fruit(); break;
        case clothes: case op_shop: case department: case discount: s.clothes(); break;
        case shoes: s.shoes(); break;
        case jewellery: s.jewels(); break;
        case bank: case post_office: case phones: case optometrist: s.service(); break;
        case hairdresser: s.hair(); break;
        case chemist: s.shelves(10, 5, "white_concrete", "white_concrete"); break;
        case newsagent: s.shelves(8, 4, "light_gray_concrete", "white_concrete"); break;
        case bottle_shop: s.shelves(9, 3, "spruce_planks", "dark_oak_planks"); break;
        case books: s.shelves(8, 8, "dark_oak_planks", "spruce_planks"); break;
        case toys: s.shelves(4, 1, "light_blue_concrete", "yellow_concrete"); break;
        case office_goods: s.shelves(6, 11, "light_gray_concrete", "white_concrete"); break;
        case hardware: s.shelves(11, 2, "smooth_stone", "green_concrete"); break;
        case supermarket: case electronics: case milk_bar: case servo: case pub: case club: case nursery:
            s.shelves(2, 3, "white_concrete", "white_concrete");
            break;
    }
}

}  // namespace shops

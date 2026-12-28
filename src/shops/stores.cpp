// The inside of department, discount and electronics stores: departments laid out like tiles, with wide walks between.
#include <algorithm>
#include <array>
#include <string>

#include "shops/fittings.hpp"
#include "shops/letters.hpp"

namespace shops {

namespace {

enum class Section : std::uint8_t { perfume, bags, women, men, children, shoes, beds, kitchen, toys, books, sport, garden, sofas, screens, sale, crockery };

constexpr int kTile = 8;  // a department is this wide and deep, with a walk of two after it
constexpr int kPitch = kTile + 2;

// Clothes on a rail: coats below, the rail above.
void rail(const Kit& k, int u0, int v, int u1, std::uint64_t seed) {
    static constexpr std::array kCloth{"light_gray_wool", "blue_wool", "white_wool", "pink_wool", "brown_wool", "gray_wool", "black_wool", "red_wool", "light_blue_wool", "green_wool"};
    const std::string chain = k.axis("iron_chain", Side::right);
    for (int u = u0; u <= u1; ++u) {
        k.furnish(u, 1, v, kCloth[hash_at(seed, u / 2, 1, v) % kCloth.size()]);
        k.furnish(u, 2, v, chain);
    }
}

void dummy(const Kit& k, int u, int v, std::string_view coat, std::string_view trousers) {
    k.furnish(u, 1, v, trousers);
    k.furnish(u, 2, v, coat);
    k.furnish(u, 3, v, "skeleton_skull[rotation=8,powered=false]");
}

void table(const Kit& k, int u, int v, std::string_view top, std::string_view on, std::uint64_t seed) {
    for (int b = 0; b < 2; ++b) {
        for (int a = 0; a < 3; ++a) {
            k.furnish(u + a, 1, v + b, top);
            if (hash_at(seed, u + a, 7, v + b) % 4 != 0) {
                k.furnish(u + a, 2, v + b, on);
            }
        }
    }
}

// Fills the tile whose near left corner is (u, v).
void fit_section(const Kit& k, int u, int v, int wide, int deep, Section what, std::uint64_t seed, const Brand& b) {
    static constexpr std::array kCarpets{"white_carpet", "light_blue_carpet", "pink_carpet", "gray_carpet", "red_carpet", "yellow_carpet", "brown_carpet"};
    const int u1 = u + wide - 1, v1 = v + deep - 1;
    const auto any = [&](const auto& list, int n) { return list[hash_at(seed, u, n, v) % list.size()]; };
    switch (what) {
        case Section::perfume:
            // A square counter with somebody in the middle.
            for (int a = u + 1; a < u1; ++a) {
                for (int c = v + 1; c < v1; ++c) {
                    const bool edge = a == u + 1 || a == u1 - 1 || c == v + 1 || c == v1 - 1;
                    if (edge && !(a == u1 - 1 && c == v + 3)) {
                        k.put(a, 1, c, (a + c) % 3 == 0 ? "sea_lantern" : "smooth_quartz");
                        k.put(a, 2, c, (a + c) % 2 == 0 ? "glass" : "pink_candle[candles=3,lit=false,waterlogged=false]");
                    }
                }
            }
            k.put(u + 3, 2, v + 1, air);
            k.spot(std::string("work: ") + std::string(b.name) + " beauty counter", u + 3, 0, v + 2);
            k.spot(std::string("queue: ") + std::string(b.name) + " beauty counter", u + 3, 0, v);
            break;
        case Section::bags:
            for (int c = v + 1; c < v1; c += 3) {
                for (int a = u + 1; a < u1; ++a) {
                    k.furnish(a, 1, c, "dark_oak_planks");
                    k.furnish(a, 2, c, a % 2 == 0 ? "brown_candle[candles=1,lit=false,waterlogged=false]" : "flower_pot");
                }
            }
            break;
        case Section::women:
        case Section::men:
        case Section::children:
            for (int c = v + 1; c <= v1; c += 3) {
                rail(k, u, c, u + wide / 2 - 2, seed + static_cast<std::uint64_t>(c));
                rail(k, u + wide / 2 + 1, c, u1, seed + static_cast<std::uint64_t>(c) + 9);
            }
            dummy(k, u + wide / 2 - 1, v, what == Section::women ? "pink_wool" : what == Section::men ? "gray_wool" : "yellow_wool", what == Section::men ? "black_wool" : "blue_wool");
            break;
        case Section::shoes:
            for (int c = v + 1; c <= v1; c += 4) {
                for (int a = u; a <= u1; ++a) {
                    k.furnish(a, 1, c, "birch_planks");
                    k.furnish(a, 2, c, packets(seed, 15, a, c));
                    k.furnish(a, 3, c, "birch_slab[type=bottom]");
                }
                k.furnish(u + 2, 1, c + 2, k.stairs("red_wool", Side::back));
                k.furnish(u + 3, 1, c + 2, k.stairs("red_wool", Side::back));
            }
            break;
        case Section::beds: {
            static constexpr std::array kSheets{"white", "light_blue", "pink", "gray", "blue", "light_gray"};
            for (int a = u; a + 1 <= u1; a += 4) {
                for (int c = v + 1; c + 1 <= v1; c += 4) {
                    const std::string sheet = kSheets[hash_at(seed, a, 0, c) % kSheets.size()];
                    k.bed(a, 1, c, Side::back, sheet);
                    k.bed(a + 1, 1, c, Side::back, sheet);
                    k.furnish(a + 2, 1, c + 1, "birch_planks");
                    k.furnish(a + 2, 2, c + 1, "white_candle[candles=1,lit=false,waterlogged=false]");
                }
            }
            break;
        }
        case Section::kitchen:
        case Section::crockery:
            for (int a = u; a <= u1; ++a) {
                for (const int c : {v + 1, v + 4}) {
                    k.furnish(a, 1, c, a % 3 == 0 ? "smooth_quartz" : what == Section::kitchen ? "smooth_stone" : "birch_planks");
                    k.furnish(a, 2, c, a % 3 == 0 ? "cauldron" : a % 3 == 1 ? "flower_pot" : "brewing_stand[has_bottle_0=false,has_bottle_1=false,has_bottle_2=false]");
                }
                k.furnish(a, 1, v1, packets(seed, 11, a, 1));
                k.furnish(a, 2, v1, packets(seed, 6, a, 2));
            }
            break;
        case Section::toys:
        case Section::books:
        case Section::sport:
            for (int a = u; a <= u1; a += 3) {
                for (int c = v; c <= v1; ++c) {
                    for (int h = 1; h <= 2; ++h) {
                        k.furnish(a, h, c, packets(seed, what == Section::toys ? 4 : what == Section::books ? 8 : 3, c, h));
                    }
                }
            }
            break;
        case Section::garden:
            for (int a = u; a <= u1; a += 2) {
                for (int c = v + 1; c <= v1; c += 2) {
                    k.furnish(a, 1, c, (a + c) % 4 == 0 ? "potted_azalea_bush" : (a + c) % 3 == 0 ? "potted_cactus" : "potted_fern");
                }
            }
            k.furnish(u1, 1, v1, "barrel[facing=up,open=false]");
            break;
        case Section::sofas:
            sofa_group(k, u, v + 1, 0, any(std::array{"gray", "light_gray", "brown", "blue"}, 1));
            sofa_group(k, u + 4, v + 3, 0, any(std::array{"white", "red", "green", "yellow"}, 2));
            break;
        case Section::screens:
            for (int a = u; a <= u1; ++a) {
                k.furnish(a, 1, v + 3, "gray_concrete");
                k.furnish(a, 2, v + 3, a % 4 == 3 ? "gray_concrete" : "light_blue_stained_glass");
                k.furnish(a, 3, v + 3, a % 4 == 3 ? "gray_concrete" : "black_concrete");
            }
            break;
        case Section::sale:
            for (int a = u; a + 2 <= u1; a += 4) {
                for (int c = v + 1; c + 1 <= v1; c += 4) {
                    table(k, a, c, "smooth_quartz", any(kCarpets, a + c), seed);
                }
            }
            break;
    }
}

std::vector<Section> sections_of(Trade trade, int level) {
    using enum Section;
    if (trade == Trade::department) {
        switch (level) {
            case 0: return {perfume, perfume, bags, perfume, shoes, bags, women, perfume};
            case 1: return {women, women, sale, shoes, men, men, sale, children};
            default: return {beds, sofas, crockery, kitchen, beds, toys, books, sofas};
        }
    }
    return {women, men, children, sale, toys, kitchen, beds, shoes, garden, books, sport, screens, crockery, sofas};
}

}  // namespace

void fit_store(const Shop& shop, const FloorPlan& plan) {
    const Kit& k = shop.room;
    const Brand& b = shop.brand;
    const int w = k.width(), d = k.depth();
    const bool fine = b.trade == Trade::department;
    for (int v = 0; v < d; ++v) {
        for (int u = 0; u < w; ++u) {
            if (u < plan.keep_u0 || u > plan.keep_u1 || v < plan.keep_v0 || v > plan.keep_v1) {  // stairs come up through that floor
                k.put(u, 0, v, fine ? "polished_diorite" : "white_concrete");
            }
        }
    }
    hang_ceiling(k, 0, 0, w - 1, d - 1, plan.high, "white_concrete", 5);
    const auto kept = [&](int u0, int v0, int u1, int v1) { return u0 <= plan.keep_u1 && u1 >= plan.keep_u0 && v0 <= plan.keep_v1 && v1 >= plan.keep_v0; };
    if (plan.keep_u1 >= plan.keep_u0) {
        k.clear(plan.keep_u0, plan.high, plan.keep_v0, plan.keep_u1, plan.high, plan.keep_v1);
    }

    const std::vector<Section> sections = sections_of(b.trade, plan.level);
    const int front = plan.tills ? 9 : 3;
    auto turn_of = static_cast<std::size_t>(shop.seed % sections.size());
    const int columns = std::max(1, (w - 1) / kPitch), rows = std::max(1, (d - front - 1) / kPitch);
    const int wide = (w - 2 * (columns + 1)) / columns, deep = (d - 1 - front - 2 * rows) / rows;
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            const int u = 2 + column * (wide + 2), v = front + row * (deep + 2);
            const Section what = sections[turn_of++ % sections.size()];
            if (kept(u - 1, v - 1, u + wide, v + deep)) {
                continue;
            }
            const std::string_view floor = what == Section::women || what == Section::men || what == Section::beds ? (fine ? "birch_planks" : "light_gray_concrete")
                                           : what == Section::sofas || what == Section::books                      ? "spruce_planks"
                                                                                                                  : (fine ? "smooth_quartz" : "light_gray_concrete");
            k.box(u, 0, v, u + wide - 1, 0, v + deep - 1, floor);
            fit_section(k, u, v, wide, deep, what, hash_at(shop.seed, column, row, plan.level), b);
        }
    }
    // Goods stand along the walls too, under a band of colour.
    for (int v = front; v < d; ++v) {
        for (const int u : {0, w - 1}) {
            if (!kept(u, v, u, v)) {
                k.furnish(u, 1, v, packets(shop.seed, 15, v, u));
                k.furnish(u, 2, v, packets(shop.seed, fine ? 15 : 6, v, u + 1));
                k.put(u, 3, v, fine ? "birch_slab[type=bottom]" : std::string(b.accent));
            }
        }
    }
    for (int u = 1; u < w - 1; ++u) {
        if (!kept(u, d - 1, u, d - 1)) {
            k.furnish(u, 1, d - 1, packets(shop.seed, 11, u, 1));
            k.furnish(u, 2, d - 1, packets(shop.seed, 4, u, 2));
            k.put(u, 3, d - 1, fine ? "birch_slab[type=bottom]" : std::string(b.accent));
        }
    }
    if (plan.tills) {
        // Tills in a row beside the way out.
        const int from = plan.door1 + 4;
        for (int u = from; u + 2 < w - 1 && u < from + 28; u += 4) {
            k.box(u, 1, 4, u, 1, 6, std::string(b.board));
            k.put(u, 2, 4, "black_stained_glass_pane");
            k.put(u + 1, 1, 6, std::string(b.board));
            shop.till("checkout", u + 1, 5, u - 1, 5);
        }
        trolleys(k, 0, 1, 6, Side::back);
    }
    k.spot(std::string(b.name) + " back wall", w / 2 - (w / 2 - 2) % (wide + 2) - 1, 0, d - 2);
}

void fit_electronics(const Shop& shop, const FloorPlan& plan) {
    const Kit& k = shop.room;
    const Brand& b = shop.brand;
    const int w = k.width(), d = k.depth();
    k.box(0, 0, 0, w - 1, 0, d - 1, "gray_concrete");
    // Black overhead and yellow at eye level, as crowded as it can be.
    hang_ceiling(k, 0, 0, w - 1, d - 1, plan.high, "black_concrete", 4);
    // A wall of televisions along the back.
    for (int u = 0; u < w; ++u) {
        for (int h = 1; h < plan.high; ++h) {
            static constexpr std::array kPictures{"light_blue_concrete", "lime_concrete", "magenta_concrete", "orange_concrete", "cyan_concrete", "blue_concrete"};
            const int row = (h - 1) / 3, column = u / 5;
            const bool frame = u % 5 == 4 || (h - 1) % 3 == 2;
            k.put(u, h, d - 1, h == 1 ? "black_concrete" : frame ? "black_concrete" : kPictures[hash_at(shop.seed, column, row, 0) % kPictures.size()]);
        }
    }
    for (int v = 8; v < d - 2; ++v) {
        for (const int u : {0, w - 1}) {
            k.put(u, 1, v, packets(shop.seed, 3, v, 1));
            k.put(u, 2, v, packets(shop.seed, 11, v, 2));
            k.put(u, 3, v, "yellow_concrete");
        }
    }
    // Bins of records and films, then benches with laptops, telephones and cameras.
    for (int u = 3; u + 1 < w - 3; u += 5) {
        for (int v = 10; v <= d - 6; ++v) {
            if (v == d / 2 + 1 || v == d / 2 + 2) {
                continue;  // a walk across
            }
            const bool near = v < d / 2;
            for (const int side : {0, 1}) {
                k.put(u + side, 1, v, near ? "bookshelf" : "smooth_quartz");
                if (near) {
                    k.put(u + side, 2, v, v % 5 == 0 ? "yellow_concrete" : packets(shop.seed, 4, v, side));
                } else if (v % 2 == 0) {
                    k.put(u + side, 2, v, v % 4 == 0 ? "heavy_weighted_pressure_plate[power=0]" : "light_weighted_pressure_plate[power=0]");
                }
            }
        }
    }
    const int from = plan.door1 + 4;
    for (int u = from; u + 2 < w - 1; u += 4) {
        k.box(u, 1, 4, u, 1, 6, "yellow_concrete");
        k.put(u, 2, 4, "black_stained_glass_pane");
        k.put(u + 1, 1, 6, "black_concrete");
        shop.till("checkout", u + 1, 5, u - 1, 5);
    }
    k.spot(std::string(b.name) + " television wall", w / 2, 0, d - 3);
}

}  // namespace shops

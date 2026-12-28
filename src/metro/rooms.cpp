#include "metro/rooms.hpp"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <format>
#include <string>

namespace metro {

namespace {

class Fitter {
public:
    Fitter(const Kit& room, int door, std::uint64_t seed) : k_(room), door_(door), seed_(seed), w_(room.width()), d_(room.depth()) {}

    void fit(RoomKind kind) {
        trading_ = kind == RoomKind::canteen || std::ranges::contains(kShops, kind);
        switch (kind) {
            case RoomKind::desks: desks(); break;
            case RoomKind::meeting: table(w_ / 2, d_ / 2, std::max(1, w_ - 5), std::max(1, d_ - 4), "dark_oak"); screen_on_back(); break;
            case RoomKind::lounge: lounge("cyan"); break;
            case RoomKind::canteen: cafe_tables("spruce"); serve(kind, "smooth_quartz", {"cake[bites=0]", "potted_red_tulip"}, {"smoker", "water_cauldron[level=3]", "barrel[facing=up]", "furnace"}); break;
            case RoomKind::home: home(); break;
            case RoomKind::classroom: classroom(); break;
            case RoomKind::science: science(); break;
            case RoomKind::bookcases: bookcases(); break;
            case RoomKind::ward: ward(); break;
            case RoomKind::surgery: surgery(); break;
            case RoomKind::waiting: waiting(); break;
            case RoomKind::hotel: hotel(); break;
            case RoomKind::cell: cell(); break;
            case RoomKind::office: office(); break;
            case RoomKind::store: racks({"barrel[facing=up]", "spruce_planks", "barrel[facing=up]", "crafting_table"}, 2); break;
            case RoomKind::grocer: racks({"melon", "pumpkin", "hay_block[axis=y]", "barrel[facing=up]", "composter[level=8]", "dried_kelp_block"}, 1); serve(kind, "spruce_planks", {"melon", "pumpkin", "cake[bites=0]"}, {"barrel[facing=up]", "melon", "honeycomb_block", "pumpkin"}); break;
            case RoomKind::bakery: shelves("hay_block[axis=y]", "smoker"); serve(kind, "birch_planks", {"cake[bites=0]", "cake[bites=0]", "hay_block[axis=y]"}, {"smoker", "furnace", "barrel[facing=up]"}); break;
            case RoomKind::books: bookcases(); serve(kind, "spruce_planks", {"bookshelf", "lantern[hanging=false]"}, {"bookshelf", "chiseled_bookshelf"}); break;
            case RoomKind::clothes: racks({"white_wool", "red_wool", "light_blue_wool", "yellow_wool", "pink_wool", "black_wool"}, 2); serve(kind, "birch_planks", {"red_carpet", "light_blue_carpet"}, {"pink_wool", "white_wool", "yellow_wool"}); break;
            case RoomKind::cafe: cafe_tables("oak"); serve(kind, "dark_oak_planks", {"cake[bites=0]", "potted_red_tulip"}, {"smoker", "water_cauldron[level=3]", "barrel[facing=up]", "furnace"}); break;
            case RoomKind::florist: florist(); serve(kind, "stripped_oak_wood[axis=y]", {"potted_poppy", "potted_allium", "potted_cornflower"}, {"moss_block", "flowering_azalea_leaves[persistent=true]"}); break;
            case RoomKind::electronics: electronics(); serve(kind, "smooth_quartz", {"redstone_lamp[lit=false]", "note_block"}, {"black_stained_glass", "redstone_lamp[lit=false]", "note_block"}); break;
            case RoomKind::furniture: showroom(); serve(kind, "dark_oak_planks", {"lantern[hanging=false]", "potted_fern"}, {"bookshelf", "barrel[facing=up]"}); break;
            case RoomKind::toys: racks({"red_wool", "yellow_concrete", "slime_block", "note_block", "lime_wool", "blue_concrete"}, 2); serve(kind, "yellow_concrete", {"slime_block", "note_block"}, {"red_wool", "lime_wool", "blue_concrete"}); break;
            case RoomKind::pharmacy: racks({"white_concrete", "white_shulker_box[facing=up]", "lime_concrete", "white_concrete"}, 2); serve(kind, "smooth_quartz", {"white_shulker_box[facing=up]", "lime_concrete"}, {"white_shulker_box[facing=up]", "white_concrete", "lime_concrete"}); break;
            case RoomKind::gym: gym(); break;
            case RoomKind::dormitory: dormitory(); break;
            case RoomKind::locker: lockers(); break;
            case RoomKind::bedroom: bedroom(); break;
            case RoomKind::living: living(); break;
            case RoomKind::bath: bath(); break;
        }
    }

private:
    int goods_end() const { return trading_ ? counter_row() - 1 : d_ - 1; }
    bool free(int u, int v) const { return v > 0 && u != door_ && u >= 0 && v < d_ && u < w_; }
    bool put(int u, int h, int v, std::string_view state) const { return free(u, v) && k_.furnish(u, h, v, state); }
    void bed(int u, int v, Side head, std::string_view colour) const {
        if (free(u, v) && free(u + du(head), v + dv(head))) {
            k_.bed(u, 1, v, head, colour);
        }
    }
    std::uint64_t roll(int a, int b = 0) const { return hash_at(seed_, a, b, 0); }
    std::string chair(Side back, std::string_view wood = "spruce") const { return k_.stairs(wood, back); }

    void table(int cu, int cv, int long_u, int long_v, std::string_view wood) const {
        const int u0 = cu - long_u / 2, v0 = cv - long_v / 2;
        for (int v = 0; v < long_v; ++v) {
            for (int u = 0; u < long_u; ++u) {
                put(u0 + u, 1, v0 + v, std::string(wood) + "_slab[type=top]");
            }
            put(u0 - 1, 1, v0 + v, chair(Side::left));
            put(u0 + long_u, 1, v0 + v, chair(Side::right));
        }
    }

    void screen_on_back() const {
        for (int u = w_ / 2 - 1; u <= w_ / 2 + 1; ++u) {
            put(u, 1, d_ - 1, "smooth_quartz_slab[type=top]");
            put(u, 2, d_ - 1, "black_stained_glass_pane");
        }
    }

    // Pairs of desks face each other across a low screen.
    void desks() const {
        for (int v = 1; v + 2 < d_; v += 5) {
            for (int u = 1; u + 1 < w_; u += 4) {
                for (int i = 0; i < 2; ++i) {
                    for (const int side : {0, 1}) {
                        if (put(u + i, 1, v + 1 + side, "smooth_quartz_slab[type=top]") && roll(u + i, v + side) % 4 != 0) {
                            put(u + i, 2, v + 1 + side, roll(u, v + side) % 5 == 0 ? "potted_fern" : "black_stained_glass_pane");
                        }
                    }
                }
                put(u, 1, v, chair(Side::front, "warped"));
                put(u + 1, 1, v + 3, chair(Side::back, "warped"));
            }
        }
    }

    void lounge(std::string_view colour) const {
        for (int v = 1; v + 2 < d_; v += 5) {
            for (int u = 1; u + 3 < w_; u += 6) {
                for (int i = 0; i < 4; ++i) {
                    for (int j = 0; j < 3; ++j) {
                        const bool sofa = j == 2 && i < 3, low_table = j == 0 && i == 1;
                        put(u + i, 1, v + j, sofa ? chair(Side::back, "quartz") : low_table ? std::string("birch_slab[type=bottom]") : std::string(colour) + "_carpet");
                    }
                }
                put(u + 3, 1, v + 3, "potted_azalea_bush");
            }
        }
    }

    void cafe_tables(std::string_view wood) const {
        const std::string leg = std::format("{}_fence", wood), top = std::format("{}_pressure_plate[powered=false]", wood);
        for (int v = 1; v < goods_end(); v += 3) {
            for (int u = 1; u + 1 < w_; u += 4) {
                if (put(u, 1, v, leg)) {
                    put(u, 2, v, top);
                }
                put(u - 1, 1, v, chair(Side::left, wood));
                put(u + 1, 1, v, chair(Side::right, wood));
            }
        }
    }

    // The row of the counter. Shallow rooms have no space for goods behind the keeper.
    int counter_row() const { return d_ < 7 ? d_ - 2 : d_ - 3; }

    // A counter across the back, with free floor on both sides; its flap is the free line from the door.
    void serve(RoomKind kind, std::string_view block, std::initializer_list<std::string_view> wares, std::initializer_list<std::string_view> wall) const {
        const int row = counter_row();
        for (int u = 0; u < w_; ++u) {
            if (put(u, 1, row, block) && u % 3 != 1) {
                put(u, 2, row, wares.begin()[static_cast<std::size_t>(u) % wares.size()]);
            }
            if (row + 2 < d_) {
                for (int h = 1; h <= 2; ++h) {
                    const std::string_view what = wall.begin()[static_cast<std::size_t>(u + h * 2) % wall.size()];
                    if (what == "smoker" || what == "furnace") {
                        put(u, h, d_ - 1, k_.facing(what, Side::front, "lit=false"));
                    } else {
                        put(u, h, d_ - 1, what);
                    }
                }
            }
        }
        // The place nearest the flap where both sides can be walked to; a pillar may stand in the way on one side.
        const auto open = [&](int u, int v) { return k_.empty(u, 1, v) && k_.empty(u, 2, v); };
        for (const int side : {1, -1}) {
            for (int u = door_; u >= 0 && u < w_ && open(u, row + 1) && open(u, row - 1); u += side) {
                if (u != door_ && !k_.empty(u, 1, row)) {
                    k_.spot(std::format("work: {}", name_of(kind)), u, 0, row + 1);
                    k_.spot(std::format("queue: {}", name_of(kind)), u, 0, row - 1);
                    return;
                }
            }
        }
    }

    void shelves(std::string_view low, std::string_view high) const {
        for (int v = 2; v < goods_end(); ++v) {
            put(0, 1, v, low);
            put(w_ - 1, 1, v, high == "smoker" ? k_.facing("smoker", Side::left, "lit=true") : std::string(high));
        }
    }

    template <std::size_t Count>
    void racks_of(const std::array<std::string_view, Count>& goods, int high) const {
        for (int u = 0; u < w_; u += 3) {
            for (int v = 2; v < goods_end(); ++v) {
                for (int h = 1; h <= high; ++h) {
                    put(u, h, v, goods[roll(u + h * 31, v / 2) % Count]);
                }
            }
        }
    }
    void racks(std::initializer_list<std::string_view> goods, int high) const {
        std::array<std::string_view, 6> all{};
        for (std::size_t i = 0; i < all.size(); ++i) {
            all[i] = goods.begin()[i % goods.size()];
        }
        racks_of(all, high);
    }

    void bookcases() const { racks({"bookshelf", "bookshelf", "bookshelf", "chiseled_bookshelf"}, 3); }

    // One home: kitchen by the door, bed in the far corner, a sofa by the window.
    void home() const {
        static constexpr std::array kColours{"light_blue", "red", "lime", "white", "purple", "orange", "cyan", "yellow"};
        const std::string_view colour = kColours[roll(1) % kColours.size()];
        const bool flip = roll(2) % 2 == 0;
        const auto at = [&](int u) { return flip ? w_ - 1 - u : u; };
        const Side left = flip ? Side::right : Side::left, right = across(left);
        // Kitchen along one side.
        put(at(0), 1, 1, k_.facing("smoker", right, "lit=false"));
        put(at(0), 1, 2, "water_cauldron[level=3]");
        put(at(0), 1, 3, "crafting_table");
                // Sleeping.
        bed(at(w_ - 2), d_ - 1, right, colour);
        put(at(w_ - 1), 1, d_ - 2, "bookshelf");
        put(at(w_ - 1), 2, d_ - 2, "potted_fern");
        // Living.
        for (int i = 0; i < 3 && i < w_ - 4; ++i) {
            put(at(1 + i), 1, d_ - 2, chair(Side::back, roll(3) % 2 == 0 ? "quartz" : "dark_oak"));
            put(at(1 + i), 1, d_ - 3, std::string(colour) + "_carpet");
        }
        if (d_ > 6) {
            put(at(1), 1, d_ - 5, "oak_fence");
            put(at(1), 2, d_ - 5, "oak_pressure_plate[powered=false]");
            put(at(0), 1, d_ - 5, chair(left, "oak"));
            put(at(2), 1, d_ - 5, chair(right, "oak"));
        }
        if (w_ > 7) {
            put(at(w_ - 1), 1, 1, "bookshelf");
            put(at(w_ - 1), 2, 1, "bookshelf");
            put(at(w_ - 1), 1, 2, k_.facing("chest", left));
        }
    }

    void classroom() const {
        // Rows look towards a blackboard on the right-hand wall.
        for (int v = 1; v < d_ - 1; ++v) {
            put(w_ - 1, 1, v, "spruce_planks");
            put(w_ - 1, 2, v, "green_terracotta");
            put(w_ - 1, 3, v, "green_terracotta");
        }
        put(w_ - 3, 1, d_ / 2, "dark_oak_slab[type=top]");
        for (int u = 1; u < w_ - 4; u += 2) {
            for (int v = 1; v < d_; v += 2) {
                put(u, 1, v, "birch_slab[type=top]");
                put(u - 1, 1, v, chair(Side::left, "birch"));
            }
        }
    }

    void science() const {
        for (int u = 1; u < w_ - 1; u += 3) {
            for (int v = 2; v < d_ - 1; ++v) {
                put(u, 1, v, "smooth_quartz");
                put(u, 2, v, roll(u, v) % 3 == 0 ? "brewing_stand" : roll(u, v) % 3 == 1 ? "potted_warped_fungus" : "white_candle[candles=2,lit=false,waterlogged=false]");
            }
        }
    }

    void ward() const {
        for (int v = 1; v < d_ - 1; v += 3) {
            bed(1, v, Side::left, "white");
            bed(w_ - 2, v, Side::right, "white");
            put(0, 1, v + 1, "smooth_quartz");
            put(w_ - 1, 1, v + 1, "smooth_quartz");
            put(0, 2, v + 1, "potted_oxeye_daisy");
        }
    }

    void surgery() const {
        const int cu = w_ / 2 == door_ ? w_ / 2 - 1 : w_ / 2;
        put(cu, 1, d_ / 2, "smooth_quartz_slab[type=top]");
        put(cu, 1, d_ / 2 + 1, "smooth_quartz_slab[type=top]");
        for (int u = 0; u < w_; ++u) {
            put(u, 1, d_ - 1, u % 2 == 0 ? "iron_block" : "water_cauldron[level=3]");
        }
        put(0, 1, 2, "brewing_stand");
        put(w_ - 1, 1, 2, "sea_lantern");
    }

    void waiting() const {
        for (int v = 2; v < d_ - 1; v += 3) {
            for (int u = 0; u < w_; ++u) {
                if (u % 5 != 4) {
                    put(u, 1, v, chair(Side::back, "prismarine"));
                }
            }
        }
        put(0, 1, d_ - 1, "potted_azalea_bush");
    }

    void hotel() const {
        const bool flip = door_ > w_ / 2;
        const auto at = [&](int u) { return flip ? w_ - 1 - u : u; };
        const Side wall = flip ? Side::left : Side::right;
        // A double bed, a desk by the window and a small bathroom.
        bed(at(w_ - 2), d_ - 2, wall, "red");
        bed(at(w_ - 2), d_ - 3, wall, "red");
        put(at(w_ - 1), 1, d_ - 1, "dark_oak_planks");
        put(at(w_ - 1), 2, d_ - 1, "lantern[hanging=false]");
        put(at(0), 1, d_ - 1, "dark_oak_slab[type=top]");
        put(at(0), 1, d_ - 2, chair(Side::front, "dark_oak"));
        put(at(w_ - 1), 1, 1, "water_cauldron[level=3]");
        put(at(w_ - 2), 1, 1, chair(Side::front, "quartz"));
        put(at(0), 1, 2, k_.facing("chest", across(flip ? Side::right : Side::left)));
    }

    void cell() const {
        for (int u = 0; u < w_; ++u) {
            for (int h = 1; h <= 3; ++h) {
                put(u, h, 2, "iron_bars");  // the way in is the free line from the door
            }
        }
        bed(1, d_ - 1, Side::left, "gray");
        put(w_ - 1, 1, d_ - 1, "cauldron");
    }

    void office() const {
        const int cu = w_ / 2 == door_ ? w_ / 2 + 1 : w_ / 2;
        for (int u = cu - 1; u <= cu + 1; ++u) {
            put(u, 1, d_ / 2, "dark_oak_slab[type=top]");
        }
        put(cu, 1, d_ / 2 + 1, chair(Side::back, "dark_oak"));
        put(cu, 2, d_ / 2, "black_stained_glass_pane");
        for (int v = 1; v < d_; ++v) {
            put(0, 1, v, "bookshelf");
            if (v % 3 != 0) {
                put(0, 2, v, "bookshelf");
            }
        }
        put(w_ - 1, 1, d_ - 1, "potted_fern");
        put(w_ - 1, 1, 1, chair(Side::right, "dark_oak"));
    }

    void florist() const {
        static constexpr std::array kPots{"potted_red_tulip", "potted_oxeye_daisy", "potted_allium", "potted_cornflower", "potted_poppy", "potted_blue_orchid"};
        for (int u = 0; u < w_; u += 3) {
            for (int v = 2; v < goods_end(); ++v) {
                put(u, 1, v, v % 2 == 0 ? "moss_block" : "stripped_oak_wood[axis=y]");
                put(u, 2, v, kPots[roll(u, v) % kPots.size()]);
            }
        }
    }

    void electronics() const {
        for (int u = 0; u < w_; u += 3) {
            for (int v = 2; v < goods_end(); ++v) {
                put(u, 1, v, "smooth_quartz_slab[type=top]");
                put(u, 2, v, roll(u, v) % 3 == 0 ? "redstone_lamp[lit=false]" : roll(u, v) % 3 == 1 ? "black_stained_glass_pane" : "note_block");
            }
        }
    }

    void showroom() const {
        for (int v = 2; v + 2 < goods_end(); v += 4) {
            bed(1, v, Side::left, roll(v) % 2 == 0 ? "lime" : "orange");
            put(w_ - 1, 1, v, chair(Side::right, "dark_oak"));
            put(w_ - 1, 1, v + 1, chair(Side::right, "dark_oak"));
            put(w_ - 3, 1, v, "dark_oak_slab[type=bottom]");
            put(0, 1, v + 1, "bookshelf");
            put(0, 2, v + 1, "lantern[hanging=false]");
        }
    }

    void gym() const {
        for (int u = 0; u < w_; u += 3) {
            put(u, 1, d_ - 2, "black_concrete_slab[type=bottom]");
            put(u, 1, d_ - 1, "iron_bars");
            put(u, 2, d_ - 1, "black_stained_glass_pane");
            put(u, 1, 2, "anvil[facing=north]");
        }
    }

    void dormitory() const {
        for (int v = 1; v < d_; v += 2) {
            bed(1, v, Side::left, "blue");
            bed(w_ - 2, v, Side::right, "blue");
        }
    }

    void lockers() const {
        for (int v = 1; v < d_; ++v) {
            for (int h = 1; h <= 2; ++h) {
                put(0, h, v, "iron_block");
                put(w_ - 1, h, v, v % 2 == 0 ? "iron_block" : "light_gray_concrete");
            }
        }
        for (int v = 2; v < d_ - 1; ++v) {
            put(w_ / 2, 1, v, "spruce_slab[type=bottom]");
        }
    }

    void bedroom() const {
        static constexpr std::array kColours{"light_blue", "red", "lime", "white", "purple", "orange", "cyan", "pink"};
        const std::string_view colour = kColours[roll(1) % kColours.size()];
        const bool flip = door_ < w_ / 2;  // the bed stands away from the door
        const auto at = [&](int u) { return flip ? w_ - 1 - u : u; };
        const Side wall = flip ? Side::right : Side::left;
        bed(at(1), d_ - 1, wall, colour);
        bed(at(1), d_ - 2, wall, colour);
        put(at(0), 1, 1, "bookshelf");
        put(at(0), 2, 1, roll(3) % 2 == 0 ? "potted_fern" : "lantern[hanging=false]");
        put(at(w_ - 1), 1, d_ - 1, "oak_slab[type=top]");
        put(at(w_ - 1), 1, d_ - 2, chair(Side::front, "oak"));
        put(at(2), 1, d_ - 2, std::string(colour) + "_carpet");
    }

    void living() const {
        for (int u = 1; u < std::min(w_ - 1, 5); ++u) {
            put(u, 1, d_ - 1, chair(Side::back, roll(1) % 2 == 0 ? "quartz" : "dark_oak"));
            put(u, 1, d_ - 2, roll(2) % 2 == 0 ? "gray_carpet" : "red_carpet");
        }
        put(0, 1, d_ - 1, "lantern[hanging=false]");
        put(w_ - 1, 1, d_ - 1, "bookshelf");
        put(w_ - 1, 2, d_ - 1, "bookshelf");
        put(w_ - 1, 1, d_ - 2, "note_block");
        put(w_ - 1, 1, 1, "potted_azalea_bush");
    }

    void bath() const {
        for (int v = 1; v < d_; ++v) {
            put(0, 1, v, v == d_ - 1 ? "smooth_quartz" : "water_cauldron[level=3]");
        }
        put(w_ - 1, 1, d_ - 1, chair(Side::back, "quartz"));
    }

    const Kit& k_;
    int door_;
    std::uint64_t seed_;
    int w_, d_;
    bool trading_ = false;
};

}  // namespace

void fit_room(const Kit& room, RoomKind kind, int door, std::uint64_t seed) { Fitter(room, door, seed).fit(kind); }

std::string_view name_of(RoomKind kind) {
    switch (kind) {
        case RoomKind::grocer: return "grocer";
        case RoomKind::bakery: return "bakery";
        case RoomKind::books: return "books";
        case RoomKind::clothes: return "clothes";
        case RoomKind::cafe: return "cafe";
        case RoomKind::florist: return "florist";
        case RoomKind::electronics: return "electronics";
        case RoomKind::furniture: return "furniture";
        case RoomKind::toys: return "toys";
        case RoomKind::pharmacy: return "pharmacy";
        case RoomKind::canteen: return "canteen";
        default: return "room";
    }
}

std::string_view colour_of(RoomKind shop) {
    switch (shop) {
        case RoomKind::grocer: return "green";
        case RoomKind::bakery: return "orange";
        case RoomKind::books: return "brown";
        case RoomKind::clothes: return "pink";
        case RoomKind::cafe: return "red";
        case RoomKind::florist: return "lime";
        case RoomKind::electronics: return "blue";
        case RoomKind::furniture: return "yellow";
        case RoomKind::toys: return "purple";
        case RoomKind::pharmacy: return "cyan";
        default: return "white";
    }
}

}  // namespace metro

#include "melbourne/houses.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "core/noise.hpp"

namespace melbourne {

using metro::Kit;
using metro::RoomKind;

ShopLook shop_look(const Town& t, std::uint64_t pick) {
    World& w = t.world();
    switch (pick % 9) {
        case 0: return {Front::italianate, t.cream, "smooth_quartz", "smooth_quartz", "glass", "waxed_oxidized_cut_copper", "white"};
        case 1: return {Front::warehouse, t.brick, "smooth_sandstone", "smooth_sandstone", "light_gray_stained_glass", "deepslate_tile", "dark"};
        case 2: return {Front::deco, w.mix({{"white_concrete", 5}, {"calcite", 1}}), "smooth_quartz", "smooth_quartz", "light_blue_stained_glass", "smooth_quartz", ""};
        case 3: return {Front::italianate, w.mix({{"white_terracotta", 6}, {"calcite", 1}}), "sandstone", "smooth_sandstone", "glass", "red_nether_brick", "white"};
        case 4: return {Front::plain, w.mix({{"brown_terracotta", 1}, {"bricks", 5}}), "stone_brick", "stone_bricks", "glass", "andesite", "dark"};
        case 5: return {Front::warehouse, w.mix({{"mud_bricks", 6}, {"packed_mud", 1}}), "polished_andesite", "polished_andesite", "gray_stained_glass", "deepslate_tile", "dark"};
        case 6: return {Front::deco, w.mix({{"light_gray_concrete", 5}, {"polished_diorite", 1}}), "polished_deepslate", "polished_deepslate", "light_gray_stained_glass", "polished_deepslate", ""};
        case 7: return {Front::italianate, w.mix({{"light_blue_terracotta", 1}, {"light_gray_concrete", 6}}), "smooth_quartz", "smooth_quartz", "glass", "waxed_weathered_cut_copper", "white"};
        default: return {Front::warehouse, w.mix({{"stone_bricks", 4}, {"tuff_bricks", 2}, {"polished_tuff", 1}}), "stone_brick", "stone_bricks", "light_gray_stained_glass", "deepslate_tile", "dark"};
    }
}

namespace {

constexpr int kShop = 5, kFloor = 4;

class Builder {
public:
    Builder(const Kit& k, const Shophouse& plan, const ShopLook& look, std::uint64_t seed)
        : k_(k), p_(plan), look_(look), seed_(seed), w_(k.width()), d_(k.depth()), top_(kShop + (plan.floors - 1) * kFloor) {}

    void build() const {
        k_.clear(0, 1, 0, w_ - 1, top_ + 6, d_ - 1);
        shell();
        front(0, false);
        roof();
        rooms();
        shops();
        if (p_.verandah) {
            verandah();
        }
    }

private:
    int level(int floor) const { return floor == 0 ? 0 : kShop + (floor - 1) * kFloor; }
    BlockId trim() const { return k_.id(look_.trim_block); }

    void shell() const {
        for (int floor = 0; floor < p_.floors; ++floor) {
            const int y = level(floor);
            k_.box(1, y, 1, w_ - 2, y, d_ - 2, floor == 0 ? "polished_andesite" : p_.homes ? "oak_planks" : "spruce_planks");
        }
        k_.ring(0, 0, 0, w_ - 1, top_, d_ - 1, look_.wall);
        // Side and back windows, small and few.
        for (int floor = 1; floor < p_.floors; ++floor) {
            const int y = level(floor);
            for (const int u : {0, w_ - 1}) {
                for (int v = 3; v < d_ - 7; v += 4) {
                    k_.box(u, y + 2, v, u, y + 3, v, look_.glass);
                }
            }
            for (int u = 2; u < w_ - 2; u += 3) {
                k_.box(u, y + 2, d_ - 1, u, y + 3, d_ - 1, look_.glass);
                k_.put(u, y + 1, d_, k_.stairs(look_.trim, Side::front, true));
            }
            k_.box(0, y, d_ - 1, w_ - 1, y, d_ - 1, trim());
        }
    }

    // The front has its wall at v = 0 with piers and ledges one block proud of it, over the footpath, and windows set back.
    void front(int v, bool) const {
        const int bays = std::max(2, (w_ - 1 + 2) / 4);
        const auto pier_at = [&](int n) { return n * (w_ - 1) / bays; };
        for (int n = 0; n < bays; ++n) {
            const int a = pier_at(n), b = pier_at(n + 1), middle = (a + b) / 2;
            const bool even = (b - a) % 2 == 0;
            for (int floor = 1; floor < p_.floors; ++floor) {
                const int y = level(floor);
                for (int u = a + 1; u < b; ++u) {
                    const bool side = (u == a + 1 || u == b - 1) && b - a > 3;
                    if (side && look_.front != Front::warehouse) {
                        continue;
                    }
                    if (look_.front == Front::warehouse) {
                        // Arches two floors high: only the topmost row of each is narrowed.
                        const bool crown = floor == p_.floors - 1;
                        k_.box(u, y + 1, v, u, y + (crown && side ? 2 : 3), v, air);
                        k_.box(u, y + 1, v + 1, u, y + 3, v + 1, look_.glass);
                        k_.put(u, y, v, crown || floor == 1 ? trim() : k_.id("polished_deepslate"));
                        if (crown && side) {
                            k_.put(u, y + 3, v, k_.stairs(look_.trim, u == a + 1 ? Side::left : Side::right, true));
                        }
                        continue;
                    }
                    const bool arch = look_.front == Front::italianate;
                    k_.box(u, y + 1, v, u, y + 2, v, air);
                    k_.put(u, y + 3, v, arch && !even ? air : look_.front == Front::deco ? k_.id(look_.glass) : trim());
                    k_.box(u, y + 1, v + 1, u, y + 3, v + 1, look_.glass);
                    if (arch && !even && u != middle) {
                        k_.put(u, y + 3, v, k_.stairs(look_.trim, u < middle ? Side::left : Side::right, true));
                    }
                    k_.put(u, y, v, trim());
                    k_.put(u, y, v - 1, k_.stairs(look_.trim, Side::back, true));
                }
                if (look_.front == Front::italianate || look_.front == Front::plain) {
                    for (int u = a; u <= b; ++u) {
                        if (k_.empty(u, y, v - 1)) {
                            k_.put(u, y, v - 1, slab(look_.trim));
                        }
                    }
                }
            }
        }
        for (int n = 0; n <= bays; ++n) {
            const int u = pier_at(n);
            k_.box(u, 1, v, u, top_, v, look_.front == Front::italianate ? Mix(trim()) : look_.wall);
            k_.box(u, 1, v - 1, u, look_.front == Front::deco ? top_ + 3 : top_ - 1, v - 1, look_.front == Front::deco ? Mix(trim()) : look_.wall);
        }
        // Cornice and parapet.
        for (int u = 0; u < w_; ++u) {
            const bool pier = (u * bays) % (w_ - 1) < bays;
            k_.put(u, top_, v, trim());
            if (look_.front != Front::deco || !pier) {
                k_.put(u, top_, v - 1, k_.stairs(look_.trim, Side::back, true));
            }
            k_.put(u, top_ + 1, v, look_.front == Front::italianate ? k_.id(pier ? look_.trim_block : look_.trim == "sandstone" ? "sandstone_wall" : "diorite_wall") : trim());
            if (look_.front == Front::italianate && pier) {
                k_.put(u, top_ + 2, v, "decorated_pot[facing=north,cracked=false,waterlogged=false]");
            }
            if (look_.front == Front::warehouse || look_.front == Front::plain) {
                k_.put(u, top_ + 1, v, look_.wall);
                k_.put(u, top_ + 2, v, slab(look_.trim));
            }
        }
        // A small gable in the middle with the year it was built.
        if (look_.front == Front::italianate || look_.front == Front::warehouse) {
            const int middle = (w_ - 1) / 2, half = 2;
            for (int i = -half; i <= half; ++i) {
                k_.box(middle + i, top_ + 1, v, middle + i, top_ + 3 - std::abs(i) / 2, v, i == 0 ? Mix(trim()) : look_.wall);
                k_.put(middle + i, top_ + 4 - std::abs(i) / 2, v, slab(look_.trim));
            }
        }
    }

    void roof() const {
        k_.box(1, top_, 1, w_ - 2, top_, d_ - 2, "smooth_stone");
        for (const int u : {0, w_ - 1}) {
            k_.box(u, top_ + 1, 0, u, top_ + 1, d_ - 1, look_.wall);
        }
        k_.box(0, top_ + 1, d_ - 1, w_ - 1, top_ + 1, d_ - 1, look_.wall);
        k_.box(1, top_ + 1, 4, 1, top_ + 4, 5, "bricks");
        k_.put(1, top_ + 5, 4, "flower_pot");
        metro::air_conditioning(k_, w_ - 4, top_ + 1, 3);
    }

    void rooms() const {
        std::vector<int> rises{kShop};
        rises.resize(static_cast<std::size_t>(p_.floors), kFloor);
        rises.front() = kShop;
        const int length = Kit::stairwell_length(rises), u = w_ - 1 - length;
        for (int floor = 0; floor < p_.floors; ++floor) {
            const int y = level(floor), high = floor == 0 ? kShop : kFloor;
            for (int a = 3; a < w_ - 2; a += 5) {
                k_.put(a, y + high, 3, "sea_lantern");
                if (d_ > 13) {
                    k_.put(a, y + high, 8, "sea_lantern");
                }
            }
        }
        k_.stairwell(u, 0, d_ - 6, rises, k_.id("white_terracotta"), "polished_andesite", true);
        if (u > 2) {
            // The rest of the back is a store or a bathroom.
            for (int floor = 0; floor < p_.floors; ++floor) {
                const int y = level(floor), high = floor == 0 ? kShop : kFloor;
                k_.put(u - 1, y + 1, d_ - 3, "barrel[facing=up,open=false]");
                k_.put(1, y + high, d_ - 4, "sea_lantern");
            }
        }
        for (int floor = 1; floor < p_.floors; ++floor) {
            const Kit room = k_.part(1, 2, w_ - 2, d_ - 8).raised(level(floor));
            static constexpr std::array kWork{RoomKind::desks, RoomKind::office, RoomKind::cafe, RoomKind::bookcases, RoomKind::meeting};
            const RoomKind kind = p_.homes ? (floor % 2 == 1 ? RoomKind::living : RoomKind::bedroom) : kWork[(seed_ + static_cast<std::uint64_t>(floor)) % kWork.size()];
            // Its door is in the wall towards the stairs, so the room is seen from the back.
            metro::fit_room(room.part(0, 0, room.width() - 1, room.depth() - 1, 2), kind, w_ - 2 - (u + 1), seed_ + static_cast<std::uint64_t>(floor));
            k_.clear(u + 1, level(floor) + 1, d_ - 7, u + 1, level(floor) + 2, d_ - 7);
            k_.spot("upstairs", u + 1, level(floor), d_ - 7);
        }
    }

    void shops() const {
        const int stairs = w_ - 1 - Kit::stairwell_length(std::vector<int>{kShop});
        for (int n = 0; n < p_.shops; ++n) {
            const int a = 1 + n * (w_ - 1) / p_.shops, b = (n + 1) * (w_ - 1) / p_.shops - 1;
            const auto kind = metro::kShops[(static_cast<std::size_t>(p_.first) - static_cast<std::size_t>(RoomKind::grocer) + static_cast<std::size_t>(n) * 3) % std::size(metro::kShops)];
            if (n > 0) {
                k_.box(a - 1, 1, 1, a - 1, kShop - 1, d_ - 8, "white_terracotta");
            }
            const int door = (b - a) / 2;
            // Glass on either side of a door that is set back under a fanlight.
            for (int u = a; u <= b; ++u) {
                const bool way = u - a == door;
                if (!k_.empty(u, 1, -1) && !way) {
                    continue;
                }
                k_.put(u, 1, 0, way ? "air" : "polished_deepslate");
                k_.box(u, 2, 0, u, 3, 0, way ? "air" : "glass");
                k_.put(u, 4, 0, std::string(metro::colour_of(kind)) + "_concrete");
                if (way) {
                    k_.clear(u, 1, -1, u, 3, -1);
                    k_.put(u, 3, 0, "glass");
                    k_.door(u, 1, 0, Side::back, "dark_oak");
                }
            }
            metro::fit_room(k_.part(a, 1, b, d_ - 8), kind, door, seed_ ^ static_cast<std::uint64_t>(n));
            if (stairs + 1 >= a && stairs + 1 <= b) {
                k_.clear(stairs + 1, 1, d_ - 8, stairs + 1, 2, d_ - 7);
            }
            k_.spot("shop", a + door, 0, 1);
        }
    }

    // A roof on slim posts over the footpath, with lace along its edge.
    void verandah() const {
        for (int u = 0; u < w_; ++u) {
            for (int v = -2; v <= -1; ++v) {
                k_.put(u, kShop, v, slab(look_.roof, v == -1));
            }
            if (!look_.lace.empty()) {
                const std::string_view fence = look_.lace == "white" ? "birch_fence" : "dark_oak_fence";
                if (u % 4 == 0 || u == w_ - 1) {
                    k_.put(u, kShop - 1, -2, fence);
                } else {
                    k_.put(u, kShop - 1, -2, k_.facing(look_.lace == "white" ? "birch_trapdoor" : "dark_oak_trapdoor", Side::front, "half=top,open=true,powered=false,waterlogged=false"));
                }
            }
        }
        k_.put(w_ / 2, kShop - 1, -1, "lantern[hanging=true]");
    }

    const Kit k_;
    const Shophouse p_;
    const ShopLook& look_;
    std::uint64_t seed_;
    int w_, d_, top_;
};

}  // namespace

void build_shophouse(const Kit& kit, const Shophouse& plan, const ShopLook& look, std::uint64_t seed) { Builder(kit, plan, look, seed).build(); }

}  // namespace melbourne

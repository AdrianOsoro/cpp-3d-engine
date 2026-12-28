// Rows of Victorian terraces with iron lace on two floors, corner shops at their ends: Carlton, Fitzroy and Richmond.
#include <array>

#include "core/noise.hpp"
#include "melbourne/houses.hpp"
#include "melbourne/quarters.hpp"
#include "metro/rooms.hpp"

namespace melbourne {

namespace {

using metro::Kit;
using metro::RoomKind;

constexpr int kHouse = 7, kDeep = 13, kUpper = 5, kEaves = 10;  // from one party wall to the next

struct TerraceLook {
    Mix wall;
    std::string trim, trim_wall, lace, door;
};

TerraceLook terrace_look(const Town& t, std::uint64_t pick) {
    World& w = t.world();
    switch (pick % 5) {
        case 0: return {t.brick, "smooth_sandstone", "sandstone_wall", "birch", "dark_oak"};
        case 1: return {w.mix({{"white_terracotta", 6}, {"calcite", 1}}), "smooth_quartz", "diorite_wall", "dark_oak", "mangrove"};
        case 2: return {w.mix({{"smooth_sandstone", 6}, {"cut_sandstone", 1}}), "smooth_quartz", "sandstone_wall", "pale_oak", "warped"};
        case 3: return {w.mix({{"packed_mud", 3}, {"mud_bricks", 4}}), "smooth_sandstone", "sandstone_wall", "birch", "spruce"};
        default: return {w.mix({{"light_gray_concrete", 6}, {"light_blue_terracotta", 1}}), "smooth_quartz", "diorite_wall", "pale_oak", "cherry"};
    }
}

// Its party wall on the left stands at u = 0; the next house, or the end of the row, brings the one on the right.
void terrace(const Kit& k, const TerraceLook& look, std::uint64_t seed) {
    const auto trim = look.trim;
    // A tiny garden behind an iron fence.
    for (int u = 0; u < kHouse; ++u) {
        k.put(u, 0, 0, "polished_deepslate");
        k.put(u, 1, 0, u == 6 ? "air" : "iron_bars");
        for (int v = 1; v <= 2; ++v) {
            k.put(u, 0, v, (u + v) % 2 == 0 ? "polished_blackstone" : "smooth_quartz");
        }
    }
    k.box(1, 0, 3, 6, 0, kDeep - 1, "spruce_planks");
    k.box(1, kUpper, 3, 6, kUpper, kDeep - 1, "spruce_planks");
    k.box(1, kEaves, 3, 6, kEaves, kDeep - 1, "white_concrete");
    for (const int v : {3, kDeep - 1}) {
        k.box(1, 1, v, 6, kEaves, v, look.wall);
    }
    // Front: door and tall window below, French doors and a window above.
    k.door(6, 1, 3, Side::back, look.door);
    k.put(6, 3, 3, "orange_stained_glass");
    k.box(2, 1, 3, 4, 3, 3, "glass");
    k.box(2, 4, 3, 4, 4, 3, trim);
    k.put(3, 1, 3, trim);
    k.door(5, kUpper + 1, 3, Side::back, look.door);
    k.put(5, kUpper + 3, 3, "glass");
    k.box(2, kUpper + 1, 3, 3, kUpper + 3, 3, "glass");
    for (const int h : {2, kUpper + 2}) {
        k.box(2, h, kDeep - 1, 4, h + 1, kDeep - 1, "glass");
    }
    // Verandah and balcony: slim posts, lace under each edge, an iron rail.
    for (int u = 0; u < kHouse; ++u) {
        k.put(u, kUpper, 1, trim == "smooth_quartz" ? "smooth_quartz" : "cut_sandstone");
        k.put(u, kUpper, 2, "spruce_planks");
        k.put(u, kUpper + 1, 1, "iron_bars");
        k.put(u, kEaves - 1, 1, slab("waxed_oxidized_cut_copper"));
        k.put(u, kEaves - 1, 2, slab("waxed_oxidized_cut_copper", true));
        const bool post = u == 0 || u == 4;
        for (const int h : {kUpper - 1, kEaves - 2}) {
            k.put(u, h, 1, post ? look.lace + "_fence" : k.facing(look.lace + "_trapdoor", Side::front, "half=top,open=true,powered=false,waterlogged=false"));
        }
        if (post) {
            k.box(u, 1, 1, u, kUpper - 2, 1, look.lace + "_fence");
            k.box(u, kUpper + 2, 1, u, kEaves - 3, 1, look.lace + "_fence");
        }
    }
    k.put(5, kUpper - 1, 2, "lantern[hanging=true]");
    // Parapet with urns, and a roof of iron behind it.
    for (int u = 0; u < kHouse; ++u) {
        k.put(u, kEaves, 2, k.stairs(trim, Side::back, true));
        k.put(u, kEaves + 1, 3, u == 0 || u == 3 ? trim : look.trim_wall);
        k.put(u, kEaves + 2, 3, u >= 2 && u <= 4 ? trim : u == 0 ? "decorated_pot[facing=north,cracked=false,waterlogged=false]" : "air");
        k.put(u, kEaves + 3, 3, u == 3 ? slab(trim) : "air");
        for (int v = 4; v < kDeep; ++v) {
            const int up = std::min(v - 4, kDeep - 1 - v) / 2;
            for (int h = 0; h < up; ++h) {
                k.put(u, kEaves + 1 + h, v, "light_gray_concrete");
            }
            k.put(u, kEaves + 1 + up, v, slab("polished_tuff"));
        }
    }
    // The party wall ends in a chimney.
    for (int v = 1; v < kDeep; ++v) {
        k.box(0, 1, v, 0, v < 3 ? kEaves : kEaves + 2, v, look.wall);
    }
    k.box(0, kEaves + 3, 6, 0, kEaves + 5, 7, "bricks");
    k.put(0, kEaves + 6, 6, "flower_pot");
    // Inside: one steep stair along the wall.
    k.flight(6, 0, 5, Side::back, kUpper, 1, "spruce", false);
    k.box(5, kUpper + 1, 5, 5, kUpper + 1, 8, "spruce_fence");
    for (const int h : {kUpper, kEaves}) {
        k.put(3, h, 6, "sea_lantern");
        k.put(4, h, 11, "sea_lantern");
    }
    metro::fit_room(k.part(1, 4, 5, 11), RoomKind::living, 4, seed);
    metro::fit_room(k.raised(kUpper).part(1, 4, 4, 10, 2), RoomKind::bedroom, 0, seed ^ 1);
    k.spot("terrace door", 6, 0, 4);
    k.spot("terrace landing", 6, kUpper, 10);
}

}  // namespace

void build_terraces(const Town& t, const Block& b, Dir front, bool shops) {
    const Kit k = t.kit(b, front);
    const std::uint64_t own = hash_at(t.seed() ^ 0x7e44, b.x0, 0, b.z0);
    const int corner = shops ? 12 : 0, houses = (k.width() - 1 - corner) / kHouse;
    k.clear(0, 1, 0, k.width() - 1, 18, kDeep - 1);
    for (int n = 0; n < houses; ++n) {
        const std::uint64_t mine = hash_at(own, n / 2, 0, 1);  // built in pairs
        terrace(k.part(n * kHouse, 0, n * kHouse + kHouse - 1, kDeep - 1), terrace_look(t, mine), mine + static_cast<std::uint64_t>(n));
    }
    const int end = houses * kHouse;
    for (int v = 1; v < kDeep; ++v) {
        k.box(end, 1, v, end, 12, v, t.brick);
    }
    if (shops) {
        // The pub or milk bar on the corner stands right at the footpath.
        static constexpr std::array kKinds{RoomKind::cafe, RoomKind::grocer, RoomKind::bakery, RoomKind::florist};
        const auto look = shop_look(t, own / 8);
        build_shophouse(k.part(end + 1, 0, k.width() - 1, kDeep - 1), {2, 1, kKinds[own / 256 % kKinds.size()], true, true}, look, own);
    }
}

}  // namespace melbourne

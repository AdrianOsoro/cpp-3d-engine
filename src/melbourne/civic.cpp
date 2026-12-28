// Parliament House on its hill of steps, the Shrine of Remembrance, and the sheds of Queen Victoria Market.
#include <algorithm>
#include <array>
#include <cmath>

#include "core/noise.hpp"
#include "melbourne/quarters.hpp"

namespace melbourne {

namespace {

using metro::Kit;

// A fluted column with a base and a capital, from h0 to h1.
void column(const Kit& k, int u, int h0, int h1, int v) {
    k.box(u, h0, v, u, h1, v, "quartz_pillar[axis=y]");
    k.put(u, h0, v, "smooth_sandstone");
    k.put(u, h1, v, "chiseled_sandstone");
}

// ---- Parliament House ----

void chamber(const Kit& k, int u0, int u1, int h, std::string_view colour) {
    // Benches face each other across the floor, with the chair at the far end.
    k.box(u0, h, 16, u1, h, 28, std::string(colour) + "_wool");
    const int middle = (u0 + u1) / 2;
    for (int v = 18; v <= 26; ++v) {
        for (const int side : {-1, 1}) {
            for (int row = 0; row < 2; ++row) {
                const int u = middle + side * (2 + row);
                if (v != 22) {
                    k.box(u, h + 1, v, u, h + row, v, "dark_oak_planks");
                    k.put(u, h + 1 + row, v, k.stairs(std::string(colour) + "_wool", side < 0 ? Side::left : Side::right));
                }
            }
        }
    }
    k.put(middle, h + 1, 28, k.stairs("dark_oak", Side::back));
    k.box(middle - 1, h + 1, 29, middle + 1, h + 6, 29, "dark_oak_planks");
    k.put(middle, h + 5, 29, "gold_block");
}

void parliament(const Town& t) {
    const Kit k = t.kit({434, 204, 466, 252}, Dir::west);
    constexpr int kWide = 49, kMid = 24, kFloor = 5, kWall = 11, kBack = 31, kTop = 18;
    const Mix stone = t.world().mix({{"smooth_sandstone", 6}, {"cut_sandstone", 1}, {"smooth_stone", 1}});
    k.clear(0, 1, 0, kWide - 1, 40, 32);
    k.box(0, 0, 0, kWide - 1, 0, 32, t.bluestone);
    k.box(0, 1, kWall, kWide - 1, kFloor, kBack, stone);
    k.box(kMid - 17, 1, 7, kMid + 17, kFloor, kWall, stone);
    // The great flight of steps, the whole width of the colonnade.
    for (int n = 0; n < kFloor; ++n) {
        for (int u = kMid - 17; u <= kMid + 17; ++u) {
            k.box(u, 1, 2 + n, u, n, 2 + n, stone);
            k.put(u, n + 1, 2 + n, k.stairs("smooth_sandstone", Side::back));
        }
    }
    k.ring(0, kFloor + 1, kWall, kWide - 1, kTop, kBack, stone);
    k.box(1, kTop, kWall + 1, kWide - 2, kTop, kBack - 1, "light_gray_concrete");
    // Behind ten columns the wall has tall round-headed windows; the wings stand forward with pilasters.
    for (int n = 0; n < 12; ++n) {
        const int u = kMid - 17 + n * 34 / 11;
        column(k, u, kFloor + 1, kTop - 4, 8);
    }
    k.box(kMid - 18, kTop - 3, 7, kMid + 18, kTop, kWall, stone);
    for (int u = kMid - 18; u <= kMid + 18; ++u) {
        k.put(u, kTop - 1, 6, k.stairs("smooth_sandstone", Side::back, true));
        k.put(u, kTop + 1, 7, u % 4 == 0 ? "smooth_sandstone" : "sandstone_wall");
    }
    for (int u = 2; u < kWide - 2; ++u) {
        const bool hidden = std::abs(u - kMid) <= 18;
        if (u % 4 == 2 && std::abs(u - kMid) > 1) {
            k.box(u, kFloor + 3, kWall, u, kFloor + 7, kWall, "glass");
            k.box(u, kFloor + 3, kBack, u, kFloor + 7, kBack, "glass");
            k.box(u, 2, kBack, u, 3, kBack, "glass");
        } else if (u % 4 == 0 && !hidden) {
            k.box(u, 1, kWall - 1, u, kTop - 2, kWall - 1, "cut_sandstone");
        }
    }
    for (int u = 0; u < kWide; ++u) {
        k.put(u, kTop + 1, kBack, "smooth_sandstone");
        if (std::abs(u - kMid) > 18) {
            k.put(u, kTop - 1, kWall - 1, k.stairs("smooth_sandstone", Side::back, true));
            k.put(u, kTop + 1, kWall, u % 4 == 0 ? "smooth_sandstone" : "sandstone_wall");
        }
    }
    // An attic over the middle, with flags.
    k.box(kMid - 9, kTop + 1, 8, kMid + 9, kTop + 4, 13, stone);
    for (int u = kMid - 10; u <= kMid + 10; ++u) {
        k.put(u, kTop + 5, 7, slab("smooth_sandstone"));
        k.box(u, kTop + 5, 8, u, kTop + 5, 13, slab("smooth_sandstone"));
    }
    k.box(kMid, kTop + 5, 10, kMid, kTop + 13, 10, "iron_bars");
    k.box(kMid + 1, kTop + 11, 10, kMid + 4, kTop + 13, 10, "blue_wool");
    k.put(kMid + 1, kTop + 13, 10, "red_wool");
    k.put(kMid + 3, kTop + 12, 10, "white_wool");
    // Inside: a vestibule, the green and the red chamber beside it, and Queen's Hall behind.
    k.box(1, kFloor, kWall + 1, kWide - 2, kFloor, kBack - 1, t.world().mix({{"polished_diorite", 1}, {"smooth_quartz", 1}}));
    for (const int u : {15, 33}) {
        k.box(u, kFloor + 1, kWall + 1, u, kTop - 1, kBack - 1, "smooth_quartz");
        k.box(u, kFloor + 1, 13, u, kFloor + 4, 15, air);
    }
    chamber(k, 2, 14, kFloor, "green");
    chamber(k, 34, 46, kFloor, "red");
    for (int v = 14; v < kBack - 1; v += 4) {
        for (const int u : {19, 29}) {
            column(k, u, kFloor + 1, kTop - 1, v);
        }
        for (const int u : {8, kMid, 40}) {
            k.put(u, kTop, v, "sea_lantern");
            k.box(u, kTop - 3, v, u, kTop - 1, v, "iron_chain[axis=y]");
            k.put(u, kTop - 4, v, "lantern[hanging=true]");
        }
    }
    k.box(kMid - 1, kFloor, kWall, kMid + 1, kFloor, kBack - 2, "red_wool");
    for (int i = -1; i <= 1; ++i) {
        k.clear(kMid + i, kFloor + 1, kWall, kMid + i, kFloor + 4, kWall);
        k.door(kMid + i, kFloor + 1, kWall, Side::back, "dark_oak", i == 1);
        k.box(kMid + i, kFloor + 3, kWall, kMid + i, kFloor + 4, kWall, "glass");
    }
    for (const int u : {kMid - 19, kMid + 19}) {
        k.box(u, 1, 3, u, 2, 3, "smooth_sandstone");
        k.put(u, 3, 3, "polished_blackstone_wall");
        k.put(u, 4, 3, "sea_lantern");
    }
    k.spot("Parliament steps", kMid, kFloor, 9);
    k.spot("Parliament Queen's Hall", kMid, kFloor, 26);
    k.spot("Parliament chamber", 8, kFloor, 17);
    k.spot("Parliament chamber", 40, kFloor, 17);
}

// ---- The Shrine of Remembrance ----

void shrine(const Town& t) {
    // Seen from the north, where its long approach begins.
    const Kit k = t.kit({331, 475, 363, 507}, Dir::north);
    constexpr int kMid = 16, kBase = 4;
    const Mix granite = t.world().mix({{"smooth_stone", 3}, {"light_gray_concrete", 3}, {"polished_andesite", 1}});
    k.clear(0, 1, 0, 32, 40, 32);
    k.box(0, 0, 0, 32, 0, 32, t.bluestone);
    // Broad terraces with steps in the middle of all four sides.
    for (int n = 0; n < kBase; ++n) {
        k.box(3 + n, n + 1, 3 + n, 29 - n, n + 1, 29 - n, granite);
        for (int a = -4; a <= 4; ++a) {
            k.put(kMid + a, n + 1, 3 + n, k.stairs("andesite", Side::back));
            k.put(kMid + a, n + 1, 29 - n, k.stairs("andesite", Side::front));
            k.put(3 + n, n + 1, kMid + a, k.stairs("andesite", Side::right));
            k.put(29 - n, n + 1, kMid + a, k.stairs("andesite", Side::left));
        }
    }
    // The body, and over it a stepped pyramid.
    k.ring(kMid - 7, kBase + 1, kMid - 7, kMid + 7, kBase + 11, kMid + 7, granite);
    k.ring(kMid - 6, kBase + 1, kMid - 6, kMid + 6, kBase + 11, kMid + 6, granite);
    for (int n = 0; n <= 7; ++n) {
        const int half = 7 - n;
        for (int a = -half; a <= half; ++a) {
            for (int b = -half; b <= half; ++b) {
                const bool shell = std::max(std::abs(a), std::abs(b)) >= half - 1;
                if (shell || n == 7) {
                    k.box(kMid + a, kBase + 12 + 2 * n, kMid + b, kMid + a, kBase + 13 + 2 * n, kMid + b, granite);
                }
            }
        }
    }
    k.put(kMid, kBase + 28, kMid, "chiseled_stone_bricks");
    // Porticoes to the north and the south, each of eight columns under a pediment.
    for (const bool north : {true, false}) {
        const auto at = [&](int v) { return north ? v : 32 - v; };
        for (int n = 0; n < 8; ++n) {
            const int u = kMid - 7 + 2 * n;
            k.box(u, kBase + 1, at(7), u, kBase + 8, at(7), "stripped_pale_oak_log[axis=y]");
            k.box(u, kBase + 1, at(7), u, kBase + 8, at(7), "quartz_pillar[axis=y]");
        }
        for (int a = -8; a <= 8; ++a) {
            const int up = (8 - std::abs(a)) / 2;
            for (int v = 7; v <= 9; ++v) {
                k.box(kMid + a, kBase + 9, at(v), kMid + a, kBase + 10 + up, at(v), granite);
                k.put(kMid + a, kBase + 11 + up, at(v), slab("smooth_stone"));
            }
        }
        for (int a = -1; a <= 1; ++a) {
            for (int v = 8; v <= 10; ++v) {
                k.clear(kMid + a, kBase + 1, at(v), kMid + a, kBase + 5, at(v));
            }
        }
    }
    // The sanctuary: dark columns round a stone set into the floor, on which light falls from above.
    k.box(kMid - 5, kBase, kMid - 5, kMid + 5, kBase, kMid + 5, "polished_andesite");
    for (const int a : {-4, -2, 2, 4}) {
        for (const int b : {-4, 4}) {
            k.box(kMid + a, kBase + 1, kMid + b, kMid + a, kBase + 10, kMid + b, "polished_blackstone");
            k.box(kMid + b, kBase + 1, kMid + a, kMid + b, kBase + 10, kMid + a, "polished_blackstone");
        }
    }
    k.box(kMid - 1, kBase, kMid, kMid + 1, kBase, kMid, "polished_blackstone");
    k.box(kMid - 2, kBase + 11, kMid - 2, kMid + 2, kBase + 11, kMid + 2, "white_stained_glass");
    k.put(kMid, kBase + 12, kMid, "sea_lantern");
    for (const int a : {-5, 5}) {
        for (const int b : {-5, 5}) {
            k.put(kMid + a, kBase + 1, kMid + b, "lantern[hanging=false]");
        }
    }
    // The approach, between lawns and beds of poppies, with a flame at its side.
    for (int z = 462; z < 475; ++z) {
        for (int x = 342; x <= 352; ++x) {
            if (from_water(x, z) > 7) {
                const int off = std::abs(x - 347);
                t.set(x, 0, z, off < 4 ? t.bluestone : t.lawn);
                if (off == 5) {
                    t.set(x, 0, z, "grass_block[snowy=false]");
                    t.set(x, 1, z, "poppy");
                }
            }
        }
    }
    for (int x = 319; x < 331; ++x) {
        for (int z = 489; z <= 493; ++z) {
            t.set(x, 0, z, t.bluestone);  // from St Kilda Road
        }
    }
    k.box(27, 0, 1, 29, 0, 3, "polished_andesite");
    k.put(28, 1, 2, "campfire[facing=north,lit=true,signal_fire=false,waterlogged=false]");
    k.spot("Shrine sanctuary", kMid, kBase, kMid - 2);
    k.spot("Shrine south steps", kMid, kBase, 26);
}

// ---- Queen Victoria Market ----

void market(const Town& t) {
    static constexpr std::array<std::string_view, 8> kGoods{"melon", "pumpkin", "hay_block[axis=y]", "red_wool", "orange_wool", "lime_wool", "honeycomb_block", "cake[bites=0]"};
    static constexpr std::array<std::string_view, 6> kCloth{"red", "white", "green", "blue", "yellow", "orange"};
    t.clear(181, 1, 2, 240, 20, 49);
    t.box(181, 0, 2, 240, 0, 49, t.world().mix({{"gray_concrete", 5}, {"polished_andesite", 1}}));
    // Five open sheds side by side: iron roofs on posts, with a lane between two rows of stalls in each.
    for (int shed = 0; shed < 5; ++shed) {
        const int x0 = 182 + shed * 11, middle = x0 + 5;
        for (int z = 4; z <= 31; ++z) {
            for (int a = -5; a <= 5; ++a) {
                const int h = 9 - std::abs(a) / 2;
                const bool light = z % 9 == 4 && std::abs(a) == 2;
                t.set(middle + a, h, z, light ? "white_stained_glass" : std::abs(a) % 2 == 1 || a == 0 ? slab("light_gray_concrete", a != 0) : std::string("light_gray_concrete"));
                if (z == 4 || z == 31) {
                    for (int g = 7; g < h; ++g) {
                        t.set(middle + a, g, z, "green_concrete");
                    }
                }
            }
            if (z % 9 == 4) {
                for (const int a : {-4, 4}) {
                    t.box(middle + a, 1, z, middle + a, 6, z, "dark_oak_fence");
                }
                t.box(middle - 4, 7, z, middle + 4, 7, z, "dark_oak_planks");
                t.set(middle, 6, z, "lantern[hanging=true]");
                continue;
            }
            const int stall = z / 3 + shed * 5;
            for (const int side : {-1, 1}) {
                const std::uint64_t pick = hash_at(0x9b, stall, side, shed);
                if (z % 9 == 0) {
                    continue;  // a way through between the stalls
                }
                t.set(middle + side * 3, 1, z, "spruce_planks");
                const auto good = kGoods[(pick + static_cast<std::uint64_t>(z % 3)) % kGoods.size()];
                t.set(middle + side * 3, 2, z, good.ends_with("_wool") ? slab(good) : std::string(good));
                t.set(middle + side * 3, 5, z, slab(std::string(kCloth[pick / 8 % kCloth.size()]) + "_wool"));
            }
        }
        t.spot("Queen Victoria Market shed", middle, 0, 20);
    }
    // The brick hall towards Victoria Street, with its cream gable.
    const Kit k = t.kit({184, 36, 236, 48}, Dir::south);
    k.ring(0, 1, 0, 52, 8, 12, t.brick);
    k.box(1, 0, 1, 51, 0, 11, "polished_diorite");
    k.box(1, 8, 1, 51, 8, 11, "white_concrete");
    for (int u = 0; u <= 52; ++u) {
        const int a = std::abs(u - 26), up = a <= 12 ? 4 + (12 - a) / 3 : 0;
        k.put(u, 5, -1, slab("waxed_oxidized_cut_copper", true));
        k.box(u, 9, 0, u, 9 + up, 0, up > 0 && a < 11 ? Mix(t.id("smooth_sandstone")) : t.brick);
        k.put(u, 10 + up, 0, slab("smooth_sandstone"));
        k.put(u, 9, 12, slab("smooth_sandstone"));
        if (u % 7 == 5 && a > 1) {
            k.box(u - 1, 2, 0, u + 1, 4, 0, "glass");
            k.box(u - 1, 2, 12, u + 1, 4, 12, "glass");
        }
        if (u % 7 == 2) {
            k.box(u, 1, -1, u, 8, -1, "bricks");
            k.box(u, 1, 13, u, 7, 13, "bricks");
        }
        if (u % 6 == 3) {
            k.put(u, 8, 6, "sea_lantern");
        }
        if (u > 2 && u < 50 && a > 2 && u % 9 != 0) {
            for (const int v : {3, 9}) {
                k.put(u, 1, v, "smooth_quartz");
                k.put(u, 2, v, u % 3 == 0 ? "light_blue_stained_glass" : slab(u % 2 == 0 ? "red_wool" : "white_wool"));
            }
        }
    }
    write(k, 21, 10, -1, "QVM", "green_concrete");
    for (const int v : {0, 12}) {
        for (int a = -1; a <= 1; ++a) {
            k.clear(26 + a, 1, v, 26 + a, 4, v);
        }
    }
    k.spot("Queen Victoria Market hall", 26, 0, 6);
}

}  // namespace

void build_parliament(const Town& t) { parliament(t); }
void build_shrine(const Town& t) { shrine(t); }
void build_market(const Town& t) { market(t); }

}  // namespace melbourne

// The State Library: a lawn with statues' plinths towards Swanston Street, a portico of eight columns, and behind it the
// round reading room, white inside, under a great dome.
#include <algorithm>
#include <cmath>
#include <numbers>

#include "melbourne/quarters.hpp"
#include "metro/rooms.hpp"

namespace melbourne {

namespace {

using metro::Kit;
using metro::RoomKind;

constexpr int kWide = 47, kMiddle = 23, kFront = 9, kBack = 24, kFloor = 2, kEaves = 13;
constexpr int kRoomV = 17;  // the middle of the reading room
constexpr double kRadius = 7.4;

void lawn(const Kit& k, const Town& t) {
    for (int v = 0; v < kFront; ++v) {
        for (int u = 0; u < kWide; ++u) {
            const bool path = std::abs(u - kMiddle) <= 4 || v == 0 || std::abs(std::abs(u - kMiddle) - 4 - v) <= 1;
            k.put(u, 0, v, path ? t.bluestone : t.lawn);
        }
    }
    for (const int u : {8, 38}) {
        k.put(u, 1, 5, "polished_andesite");
        k.put(u, 2, 5, "chiseled_stone_bricks");
        k.tree(u + (u < kMiddle ? -5 : 5), 6, Tree::oak, 0x11b);
    }
    // Two steps the whole width of the portico, good for sitting in the sun.
    for (int u = kMiddle - 9; u <= kMiddle + 9; ++u) {
        k.put(u, 1, 4, k.stairs("smooth_sandstone", Side::back));
        k.put(u, 1, 5, "smooth_sandstone");
        k.put(u, 2, 5, k.stairs("smooth_sandstone", Side::back));
        k.box(u, 1, 6, u, 2, kFront, "smooth_sandstone");
    }
}

void outside(const Kit& k, const Town& t) {
    k.box(0, 0, kFront, kWide - 1, kFloor, kBack, "smooth_sandstone");
    k.clear(0, kFloor + 1, kFront, kWide - 1, 40, kBack);
    k.ring(0, 1, kFront, kWide - 1, kEaves, kBack, t.sandstone);
    // Tall windows between pilasters; a cornice and a balustrade above.
    for (int u = 0; u < kWide; ++u) {
        const bool pilaster = u % 4 == 1;
        for (const int v : {kFront, kBack}) {
            if (u % 4 == 3 && u < kWide - 1 && u > 1) {
                k.box(u, 4, v, u, 6, v, "glass");
                k.box(u, 9, v, u, 11, v, "glass");
                k.put(u, 8, v, "chiseled_sandstone");
            }
        }
        if (pilaster && std::abs(u - kMiddle) > 9) {
            k.box(u, 1, kFront - 1, u, kEaves - 1, kFront - 1, "cut_sandstone");
        }
        if (std::abs(u - kMiddle) > 9) {
            k.put(u, kEaves, kFront - 1, k.stairs("smooth_sandstone", Side::back, true));
        }
        k.put(u, kEaves + 1, kFront, u % 4 == 1 ? "smooth_sandstone" : "sandstone_wall");
        k.put(u, kEaves + 1, kBack, "smooth_sandstone");
    }
    k.box(1, kEaves, kFront + 1, kWide - 2, kEaves, kBack - 1, "light_gray_concrete");
    for (int v = kFront; v <= kBack; ++v) {
        k.put(0, kEaves + 1, v, "smooth_sandstone");
        k.put(kWide - 1, kEaves + 1, v, "smooth_sandstone");
    }
    // The portico: eight columns carry a pediment.
    for (int n = 0; n < 8; ++n) {
        const int u = kMiddle - 9 + n * 18 / 7;
        k.box(u, kFloor + 1, 6, u, 11, 6, "quartz_pillar[axis=y]");
        k.put(u, kFloor + 1, 6, "chiseled_sandstone");
        k.put(u, 11, 6, "chiseled_sandstone");
    }
    k.box(kMiddle - 9, 12, 6, kMiddle + 9, 13, kFront - 1, "smooth_sandstone");
    for (int u = kMiddle - 10; u <= kMiddle + 10; ++u) {
        const int up = 14 + (10 - std::abs(u - kMiddle)) / 2;
        for (int v = 5; v <= kFront; ++v) {
            for (int h = 14; h < up; ++h) {
                k.put(u, h, v, v == 6 ? "cut_sandstone" : "smooth_sandstone");
            }
            k.put(u, up, v, "smooth_sandstone_slab[type=bottom]");
        }
        k.put(u, 13, 5, k.stairs("smooth_sandstone", Side::back, true));
    }
    for (const int u : {kMiddle - 5, kMiddle, kMiddle + 5}) {
        k.put(u, 11, 7, "lantern[hanging=true]");
    }
    k.box(kMiddle - 1, 3, kFront, kMiddle + 1, 5, kFront, air);
    k.box(kMiddle - 1, 6, kFront, kMiddle + 1, 6, kFront, "glass");
    for (int i = -1; i <= 1; ++i) {
        k.door(kMiddle + i, 3, kFront, Side::back, "dark_oak", i == 1);
        k.put(kMiddle + i, 5, kFront, "glass");
    }
}

void inside(const Kit& k) {
    // Rooms on both sides open into the hall round the dome.
    const Kit floor = k.raised(kFloor);
    k.box(1, kFloor, kFront + 1, kWide - 2, kFloor, kBack - 1, "spruce_planks");
    for (int u = 3; u < kWide - 2; u += 5) {
        for (const int v : {kFront + 3, kBack - 3}) {
            k.put(u, kEaves, v, "sea_lantern");
        }
    }
    for (const bool left : {true, false}) {
        const int u0 = left ? 1 : 33, u1 = left ? 13 : kWide - 2, wall = left ? 14 : 32;
        k.box(wall, kFloor + 1, kFront + 1, wall, kEaves - 1, kBack - 1, "white_terracotta");
        k.box(wall, kFloor + 1, 16, wall, kFloor + 3, 17, air);
        // Shelves in rows with ways between them.
        for (int u = u0 + 1; u <= u1 - 1; u += 3) {
            for (int v = kFront + 2; v <= kBack - 2; ++v) {
                if (v == 16 || v == 17) {
                    continue;
                }
                floor.box(u, 1, v, u, 4, v, "bookshelf");
            }
        }
        floor.spot("library stacks", left ? 13 : 33, 0, 16);
    }
    // The reading room: an octagon of galleries, desks like the spokes of a wheel, and the dome.
    constexpr int kSpring = kEaves + 3;
    for (int v = kRoomV - 9; v <= kRoomV + 9; ++v) {
        for (int u = kMiddle - 9; u <= kMiddle + 9; ++u) {
            const int a = std::abs(u - kMiddle), b = std::abs(v - kRoomV);
            const double r = std::max({static_cast<double>(a), static_cast<double>(b), (a + b) * 0.72});
            if (r > kRadius + 0.6 || v <= kFront || v >= kBack) {
                continue;
            }
            const bool wall = r > kRadius - 0.45;
            if (!wall) {
                k.clear(u, kFloor + 1, v, u, kSpring, v);
                k.put(u, kFloor, v, r < 2 ? "polished_andesite" : "red_wool");
            } else {
                for (int h = kFloor + 1; h <= kSpring + 1; ++h) {
                    const bool opening = (a <= 1 || b <= 1) && h <= kFloor + 4;
                    k.put(u, h, v, opening ? "air" : h == kFloor + 5 || h == kSpring ? "smooth_quartz" : h > kFloor + 5 && h < kFloor + 9 && (a + b) % 2 == 0 ? "bookshelf" : "white_concrete");
                }
            }
            // Desks run out from the middle along the diagonals.
            if (r > 2.5 && r < 6 && a == b) {
                k.put(u, kFloor + 1, v, "dark_oak_planks");
                if (a % 2 == 1) {
                    k.put(u, kFloor + 2, v, "lantern[hanging=false]");
                }
            }
        }
    }
    k.put(kMiddle, kFloor + 1, kRoomV, "lectern[facing=north,has_book=false,powered=false]");
    // The dome, with ribs, glass between them, and a small lantern of glass on top.
    for (int h = 0; h <= 9; ++h) {
        for (int v = kRoomV - 9; v <= kRoomV + 9; ++v) {
            for (int u = kMiddle - 9; u <= kMiddle + 9; ++u) {
                const double r = std::hypot(u - kMiddle, v - kRoomV), shell = std::hypot(r, h * 0.92);
                if (shell <= kRadius + 0.9 && shell > kRadius - 0.4) {
                    const double turn = (std::atan2(v - kRoomV, u - kMiddle) + std::numbers::pi) / (2 * std::numbers::pi) * 16;
                    const bool rib = std::fmod(turn + 0.25, 1.0) < 0.5;
                    k.put(u, kSpring + 1 + h, v, rib || h == 0 || h > 7 ? "waxed_oxidized_copper" : h % 3 == 1 ? "waxed_oxidized_cut_copper" : "white_stained_glass");
                }
            }
        }
    }
    k.box(kMiddle - 1, kSpring + 10, kRoomV - 1, kMiddle + 1, kSpring + 11, kRoomV + 1, "white_stained_glass");
    k.box(kMiddle, kSpring + 9, kRoomV, kMiddle, kSpring + 11, kRoomV, "sea_lantern");
    k.box(kMiddle - 1, kSpring + 12, kRoomV - 1, kMiddle + 1, kSpring + 12, kRoomV + 1, "waxed_oxidized_cut_copper");
    k.put(kMiddle, kSpring + 13, kRoomV, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
    k.spot("reading room", kMiddle + 1, kFloor, kRoomV - 3);
    k.spot("library portico", kMiddle, kFloor, 8);
}

}  // namespace

void build_library(const Town& t) {
    const Kit k = t.kit({315, 111, 339, 157}, Dir::west);
    lawn(k, t);
    outside(k, t);
    inside(k);
}

}  // namespace melbourne

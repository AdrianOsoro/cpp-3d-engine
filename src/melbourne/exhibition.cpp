// The Royal Exhibition Building: a long cream hall with a dome over its crossing, in the middle of Carlton Gardens.
#include <algorithm>
#include <cmath>
#include <numbers>

#include "core/noise.hpp"
#include "melbourne/quarters.hpp"

namespace melbourne {

namespace {

using metro::Kit;

constexpr Block kHall{397, 12, 459, 29};
constexpr int kEaves = 12, kMiddle = 31, kMiddleV = 8;

// Round-headed windows in two rows between pilasters.
void wall(const Kit& k, const Town& t, int v, bool front) {
    const int out = front ? -1 : 1;
    for (int u = 0; u < k.width(); ++u) {
        const int bay = std::abs(u - kMiddle) % 6;
        for (int h = 1; h <= kEaves; ++h) {
            const bool low = h >= 2 && h <= 5, high = h >= 8 && h <= 10;
            const bool window = bay >= 2 && bay <= 4 && (low || high);
            const bool head = (h == 5 || h == 10) && bay != 3;
            k.put(u, h, v, window && head ? Mix(k.id(k.stairs("smooth_sandstone", (bay == 2) == (u > kMiddle) ? Side::left : Side::right, true))) : window ? Mix(k.id("light_gray_stained_glass")) : h == 6 || h == kEaves ? Mix(k.id("smooth_quartz")) : t.cream);
        }
        if (bay == 0) {
            k.box(u, 1, v + out, u, kEaves - 1, v + out, "cut_sandstone");
        }
        k.put(u, kEaves, v + out, k.stairs("smooth_sandstone", front ? Side::back : Side::front, true));
        k.put(u, kEaves + 1, v, bay == 0 ? "smooth_quartz" : "sandstone_wall");
        if (bay == 0) {
            k.put(u, kEaves + 2, v, "decorated_pot[facing=north,cracked=false,waterlogged=false]");
        }
    }
}

void corner_tower(const Kit& k, const Town& t, int cu, int cv) {
    k.ring(cu - 2, 1, cv - 2, cu + 2, 9, cv + 2, t.cream);
    k.box(cu - 1, 9, cv - 1, cu + 1, 9, cv + 1, "smooth_quartz");
    for (const Side s : all_sides) {
        k.box(cu + du(s) * 2, 5, cv + dv(s) * 2, cu + du(s) * 2, 7, cv + dv(s) * 2, "blue_stained_glass");
    }
    for (int n = 0; n < 3; ++n) {
        k.box(cu - 2 + n, 10 + 2 * n, cv - 2 + n, cu + 2 - n, 11 + 2 * n, cv + 2 - n, n == 2 ? "waxed_oxidized_copper" : "light_gray_concrete");
    }
    k.box(cu, 16, cv, cu, 18, cv, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
}

void dome(const Kit& k, const Town& t) {
    constexpr int kDrum = 20;
    for (int v = kMiddleV - 8; v <= kMiddleV + 8; ++v) {
        for (int u = kMiddle - 8; u <= kMiddle + 8; ++u) {
            const double r = std::hypot(u - kMiddle, v - kMiddleV);
            const double turn = (std::atan2(v - kMiddleV, u - kMiddle) + std::numbers::pi) / (2 * std::numbers::pi) * 8;
            const bool rib = std::fmod(turn + 0.18, 1.0) < 0.36;
            if (r <= 6.6) {
                k.clear(u, kEaves, v, u, kDrum, v);
            }
            if (r > 5.6 && r <= 6.6) {
                k.box(u, kEaves, v, u, kDrum, v, t.cream);
                if (!rib) {
                    k.box(u, kDrum - 5, v, u, kDrum - 2, v, "light_gray_stained_glass");
                }
            }
            for (int h = 0; h <= 9; ++h) {
                // A little taller than round, like the one in Florence.
                const double shell = std::hypot(r, h * 0.78);
                if (shell <= 7.1 && shell > 6.0) {
                    k.put(u, kDrum + 1 + h, v, rib ? "smooth_quartz" : h == 0 ? "smooth_sandstone" : "gray_concrete");
                }
            }
        }
    }
    k.box(kMiddle - 1, kDrum + 10, kMiddleV - 1, kMiddle + 1, kDrum + 12, kMiddleV + 1, "smooth_quartz");
    k.box(kMiddle, kDrum + 10, kMiddleV, kMiddle, kDrum + 12, kMiddleV, "sea_lantern");
    k.put(kMiddle, kDrum + 13, kMiddleV, "gold_block");
    k.box(kMiddle, kDrum + 14, kMiddleV, kMiddle, kDrum + 17, kMiddleV, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
}

void porch(const Kit& k, const Town& t) {
    // The south porch: one great arch, two short towers beside it.
    k.box(kMiddle - 6, 1, -3, kMiddle + 6, 15, 0, t.cream);
    for (int u = kMiddle - 4; u <= kMiddle + 4; ++u) {
        const int a = std::abs(u - kMiddle), top = 8 + static_cast<int>(std::lround(std::sqrt(18.0 - a * a)));
        k.clear(u, 1, -3, u, top, -1);
        k.box(u, 1, 0, u, top, 0, "light_gray_stained_glass");
        k.put(u, top + 1, -3, "smooth_quartz");
        k.put(u, 5, 0, "smooth_quartz");
    }
    for (int a = -1; a <= 1; ++a) {
        k.clear(kMiddle + a, 1, 0, kMiddle + a, 3, 0);
    }
    k.put(kMiddle, 11, -1, "lantern[hanging=true]");
    for (const int side : {-1, 1}) {
        const int u = kMiddle + side * 6;
        k.box(u - 1, 1, -4, u + 1, 18, -2, t.cream);
        k.box(u - 1, 19, -4, u + 1, 19, -2, "smooth_quartz");
        k.box(u, 20, -3, u, 21, -3, "waxed_oxidized_copper");
        k.put(u, 22, -3, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
    }
    k.box(kMiddle - 6, 16, -3, kMiddle + 6, 16, 0, "smooth_quartz");
}

void inside(const Kit& k) {
    for (int u = 1; u < k.width() - 1; ++u) {
        for (int v = 1; v < k.depth() - 1; ++v) {
            k.put(u, 0, v, std::abs(v - kMiddleV) < 2 ? "red_wool" : (u + v) % 2 == 0 ? "birch_planks" : "oak_planks");
        }
    }
    // Galleries on columns along both walls, painted in soft colours, with a stair at each end of the hall.
    for (int u = 2; u < k.width() - 2; ++u) {
        for (const auto& [v0, v1, rail] : {std::tuple{1, 3, 3}, std::tuple{k.depth() - 4, k.depth() - 2, k.depth() - 4}}) {
            if (std::abs(u - kMiddle) <= 6) {
                continue;
            }
            k.box(u, 6, v0, u, 6, v1, "birch_planks");
            k.put(u, 7, rail, "birch_fence");
            if ((u - kMiddle) % 6 == 0) {
                k.box(u, 1, rail, u, 5, rail, "quartz_pillar[axis=y]");
                k.box(u, 7, rail, u, kEaves - 1, rail, "pink_terracotta");
            }
            if (u % 6 == 3) {
                k.put(u, 6, v0 + 1, "sea_lantern");
            }
        }
        if (u % 8 == 4 && std::abs(u - kMiddle) > 7) {
            k.box(u, kEaves - 2, kMiddleV, u, kEaves - 1, kMiddleV, "iron_chain[axis=y]");
            k.put(u, kEaves - 3, kMiddleV, "lantern[hanging=true]");
        }
    }
    k.flight(10, 0, 2, Side::left, 6, 1, "birch", true);
    k.flight(k.width() - 11, 0, k.depth() - 3, Side::right, 6, 1, "birch", true);
    k.clear(4, 7, 3, 4, 7, 3);
    k.spot("Exhibition Building", kMiddle, 0, kMiddleV);
    k.spot("Exhibition Building gallery", 3, 6, 2);
    k.spot("Exhibition Building gallery", k.width() - 4, 6, k.depth() - 3);
}

// A round fountain with three basins on the axis of the hall.
void fountain(const Town& t, int cx, int cz) {
    for (int dz = -5; dz <= 5; ++dz) {
        for (int dx = -5; dx <= 5; ++dx) {
            const double r = std::hypot(dx, dz);
            if (r <= 5.3) {
                t.clear(cx + dx, 1, cz + dz, cx + dx, 3, cz + dz);
                t.set(cx + dx, 0, cz + dz, "smooth_stone");
                t.set(cx + dx, 1, cz + dz, r > 4.3 ? "smooth_sandstone" : "water[level=0]");
            }
        }
    }
    t.box(cx, 1, cz, cx, 5, cz, "smooth_sandstone");
    t.box(cx - 1, 3, cz - 1, cx + 1, 3, cz + 1, slab("smooth_sandstone", true));
    t.set(cx, 3, cz, "smooth_sandstone");
    t.set(cx, 6, cz, slab("smooth_sandstone"));
}

}  // namespace

void build_exhibition(const Town& t) {
    const Kit k = t.kit(kHall, Dir::south);
    k.clear(-1, 1, -4, k.width(), 45, k.depth());
    k.box(0, 0, 0, k.width() - 1, 0, k.depth() - 1, "smooth_stone");
    for (int v = 0; v < k.depth(); ++v) {
        k.box(0, 1, v, 0, kEaves, v, t.cream);
        k.box(k.width() - 1, 1, v, k.width() - 1, kEaves, v, t.cream);
    }
    wall(k, t, 0, true);
    wall(k, t, k.depth() - 1, false);
    // A roof of slate with a row of lights along its ridge.
    for (int u = 0; u < k.width(); ++u) {
        for (int v = 1; v < k.depth() - 1; ++v) {
            const int up = std::min({v - 1, k.depth() - 2 - v, 5});
            k.put(u, kEaves + up, v, up == 5 && u % 3 != 0 ? "white_stained_glass" : "gray_concrete");
            if (u == 0 || u == k.width() - 1) {
                k.box(u, kEaves, v, u, kEaves + up, v, t.cream);
            }
        }
    }
    for (const int u : {2, k.width() - 3}) {
        for (const int v : {2, k.depth() - 3}) {
            k.box(u - 2, kEaves, v - 2, u + 2, kEaves, v + 2, "smooth_quartz");
        }
    }
    dome(k, t);
    inside(k);
    for (const int u : {2, k.width() - 3}) {
        for (const int v : {2, k.depth() - 3}) {
            corner_tower(k.raised(kEaves), t, u, v);
        }
    }
    porch(k, t);
    // The forecourt leads from the porch round the fountain to Victoria Street.
    for (int z = kHall.z1 + 1; z <= 49; ++z) {
        for (int x = 421; x <= 435; ++x) {
            if (std::abs(x - 428) <= 3 || std::hypot(x - 428, z - 41) < 7.5) {
                t.set(x, 0, z, t.bluestone);
            }
        }
    }
    fountain(t, 428, 41);
    t.spot("Exhibition Building porch", 428, 0, 34);
}

}  // namespace melbourne

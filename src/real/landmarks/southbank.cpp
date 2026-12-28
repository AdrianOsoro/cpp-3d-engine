// South of the river: the National Gallery behind its moat, and the fire towers on Crown's promenade.
#include <algorithm>
#include <cmath>

#include "real/landmarks/landmarks.hpp"
#include "real/landmarks/pieces.hpp"
#include "real/site.hpp"

namespace real::built {

namespace {

bool inside(const World& w, int x, int z) { return x >= w.x0() && z >= w.z0() && x < w.x0() + region_size && z < w.z0() + region_size; }

// Bluestone walls without windows, a strip of glass under a roof that sticks out, one great arch with a wall of water
// behind glass, and a moat along St Kilda Road (the building of 1968 by Roy Grounds).
void gallery(Job& j) {
    const Frame f = frame_of(j.b.outline);
    const Turned t{{f.cx, f.cz}, f.ux, f.uz};
    const double front = -f.uz > 0 ? 1 : -1;  // v that looks east, to St Kilda Road
    const BlockId glass = j.id("gray_stained_glass"), eave = j.id("polished_deepslate"), pane = j.id("light_blue_stained_glass"), fall = j.id("white_stained_glass"), ring = j.id("polished_andesite"), water = j.id("water[level=0]"), stone = j.id("deepslate_bricks"), rim = j.id(slab("polished_deepslate"));
    for (const WallSpot& s : j.shape.walls) {
        if (inside(j.world, s.x, s.z)) {
            for (const int h : {j.high - 2, j.high - 1}) {
                j.world.set(s.x, j.base + h, s.z, glass);
            }
        }
        for (int n = 1; n <= 2; ++n) {
            j.jut(s.x + n * dx(s.out), j.high, s.z + n * dz(s.out), eave);
        }
    }
    constexpr double kArch = 7, kBridge = 5, kFrom = 3, kTo = 10;
    constexpr int kDoor = 4;
    const auto out = [&](int x, int z) { return t.v(x, z) * front - f.half_v; };
    int level = 1 << 30;
    const auto in_moat = [&](int x, int z) {
        const double o = out(x, z), u = std::abs(t.u(x, z));
        return o > kFrom - 1 && o < kTo + 1 && u > kBridge - 1 && u < f.half_u - 3 && j.field.known(x, z) && j.field.owner(x, z) == -1 && j.field.street(x, z) > 4;
    };
    const int reach = static_cast<int>(f.half_u + f.half_v) + 14;
    const int cx = static_cast<int>(f.cx), cz = static_cast<int>(f.cz);
    for (int z = cz - reach; z <= cz + reach; ++z) {
        for (int x = cx - reach; x <= cx + reach; ++x) {
            if (in_moat(x, z)) {
                level = std::min(level, ground_y(j.tile, x, z));
            }
        }
    }
    each_column(j.world, t.c, reach, [&](int x, int z) {
        const double o = out(x, z), u = t.u(x, z);
        if (std::abs(u) < kArch + 1.2 && o > -4 && o < 0.8) {
            for (int h = 1; h < kArch + 1.2; ++h) {
                const double r = std::hypot(u, h - 0.5);
                const bool way = std::abs(u) < 1.6 && h <= kDoor;
                if (r < kArch) {
                    j.world.set(x, j.base + h, z, way || o > -1.6 || o < -2.8 ? air : static_cast<int>(std::floor(u)) % 3 == 0 ? fall : pane);
                } else if (r < kArch + 1.2 && o > -1.6) {
                    j.world.set(x, j.base + h, z, ring);
                }
            }
        }
        if (!in_moat(x, z)) {
            return;
        }
        const bool edge = !in_moat(x + 1, z) || !in_moat(x - 1, z) || !in_moat(x, z + 1) || !in_moat(x, z - 1);
        const int top = ground_y(j.tile, x, z);
        j.world.set(x, level - 2, z, stone);
        j.world.set(x, level - 1, z, stone);
        for (int y = level; y <= top + 2; ++y) {
            j.world.set(x, y, z, edge ? (y <= top ? stone : y == top + 1 ? rim : air) : y == level ? water : air);
        }
    });
}

// Eight stacks along the river; from their tops fire is thrown into the air every evening.
void fire_towers(Job& j) {
    const Frame f = frame_of(j.b.outline);
    const double river = f.ux > 0 ? -1 : 1;  // v that looks north
    constexpr int kTowers = 8, kFarthest = 150, kFromWater = 5, kHigh = 10;
    const BlockId stone = j.id("polished_blackstone_bricks"), light = j.id("sea_lantern"), fire = j.id("campfire[facing=north,lit=true,signal_fire=false,waterlogged=false]"), top = j.id("polished_deepslate");
    for (int n = 0; n < kTowers; ++n) {
        const double u = ((n + 0.5) / kTowers * 2 - 1) * f.half_u * 0.92;
        int shore = -1;
        for (int away = 0; away < kFarthest && shore == -1; ++away) {
            const double v = river * (f.half_v * 0.5 + away);
            const int x = static_cast<int>(std::floor(f.x(u, v))), z = static_cast<int>(std::floor(f.z(u, v)));
            bool wet = false;
            for (const Area& a : j.tile.areas) {
                wet = wet || (a.kind == AreaKind::river && holds(a.outline, x, z));
            }
            shore = wet ? away : -1;
        }
        const double v = river * (f.half_v * 0.5 + shore - kFromWater);
        const int x = static_cast<int>(std::floor(f.x(u, v))), z = static_cast<int>(std::floor(f.z(u, v)));
        if (shore < kFromWater || !inside(j.world, x, z) || !inside(j.world, x + 1, z + 1) || j.field.owner(x, z) != -1 || j.field.owner(x + 1, z + 1) != -1) {
            continue;
        }
        const int y = ground_y(j.tile, x, z);
        for (int a = 0; a <= 1; ++a) {
            for (int b = 0; b <= 1; ++b) {
                for (int h = -1; h <= kHigh; ++h) {
                    j.world.set(x + a, y + h, z + b, h == kHigh ? top : h % 4 == 3 && a == b ? light : stone);
                }
                if (a == b) {
                    j.world.set(x + a, y + kHigh + 1, z + b, fire);
                }
            }
        }
    }
}

}  // namespace

void crown_southbank(Job& j) {
    if (j.b.name == "NGV International" && j.high > 15) {
        gallery(j);
    }
    if (j.b.name == "Crown Melbourne" && j.lowest == 0 && j.shape.area > 20000) {
        fire_towers(j);
    }
}

}  // namespace real::built

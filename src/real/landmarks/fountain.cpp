// Alexandra Fountain at Charing Cross in Bendigo, of 1881: a wide basin of granite, a ring of figures and two bowls above it. Its
// place is the map's; sizes are judged by eye, and the figures are only hinted at.
#include <cmath>

#include "real/landmarks/by_hand.hpp"

namespace real {

void build_fountain(World& world, const Ground& ground) {
    constexpr Metres kPlace{-77263.7, -107497.8};
    constexpr double kBasin = 6.5, kRing = 3.2;
    constexpr int kReach = 8, kTop = 9;
    const int cx = static_cast<int>(std::floor(kPlace.x)), cz = static_cast<int>(std::floor(kPlace.z));
    if (cx - kReach < world.x0() || cz - kReach < world.z0() || cx + kReach >= world.x0() + region_size || cz + kReach >= world.z0() + region_size) {
        return;
    }
    const BlockId granite = world.id("polished_granite"), light = world.id("smooth_quartz"), water = world.id("water[level=0]"), step = world.id("polished_andesite"), lamp = world.id("sea_lantern"), column = world.id("quartz_pillar[axis=y]");
    const int y = kSea + static_cast<int>(std::floor(ground.survey->land.near(cx, cz) + 0.5F));
    for (int z = cz - kReach; z <= cz + kReach; ++z) {
        for (int x = cx - kReach; x <= cx + kReach; ++x) {
            const double ax = x - cx, az = z - cz, r = std::hypot(ax, az);
            const Cover cover = ground.cover.at(x, z);
            if (r > kBasin + 1 || cover == Cover::road || cover == Cover::tram || cover == Cover::lane) {
                continue;
            }
            for (int h = 1; h <= kTop + 4; ++h) {
                world.set(x, y + h, z, air);
            }
            world.set(x, y, z, step);
            if (r > kBasin) {
                continue;
            }
            const bool rim = r > kBasin - 1;
            world.set(x, y + 1, z, rim ? granite : water);
            if (r < 1.5) {
                for (int h = 1; h <= 5; ++h) {
                    world.set(x, y + h, z, h == 1 ? granite : light);
                }
            }
            // Eight columns with figures carry nothing; the two bowls stand on the stem.
            const double turn = std::atan2(az, ax) * 4 / 3.14159265;
            if (std::abs(r - kRing) < 0.6 && std::abs(turn - std::round(turn)) < 0.16) {
                world.set(x, y + 1, z, granite), world.set(x, y + 2, z, column), world.set(x, y + 3, z, light);
            }
            if (r < 2.6) {
                world.set(x, y + 5, z, r > 1.6 ? light : granite);
                world.set(x, y + 6, z, r > 1.6 ? world.id("smooth_quartz_slab[type=bottom,waterlogged=false]") : r > 0.5 ? world.id("light_blue_stained_glass") : light);
            }
            if (r < 1.2) {
                world.set(x, y + 8, z, light);
            }
            if (r < 0.5) {
                world.set(x, y + 7, z, column), world.set(x, y + kTop, z, light), world.set(x, y + kTop + 1, z, lamp);
            }
        }
    }
}

}  // namespace real

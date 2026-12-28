// A building never takes away water that it does not stand in: whatever a passage, a forecourt or a landmark cleared on open
// ground, water that was there flows on. Otherwise the water beside it would run into the hole.
#include <algorithm>

#include "real/site.hpp"

namespace real::built {

WaterGuard::WaterGuard(const World& world, const Tile& tile, const Field& field, BlockId water) : water_(water) {
    constexpr int kUnder = 24, kOver = 12;  // how far from the bare land's surface water is looked for
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            if (field.owner(x, z) != -1) {
                continue;
            }
            const int ground = ground_y(tile, x, z);
            for (int y = std::max(world.bottom(), ground - kUnder); y <= std::min(world.top() - 1, ground + kOver); ++y) {
                if (world.get(x, y, z) == water) {
                    wet_.push_back({x, y, z});
                }
            }
        }
    }
}

void WaterGuard::restore(World& world) const {
    for (const Vec3& at : wet_) {
        world.set_if_air(at.x, at.y, at.z, water_);
    }
}

}  // namespace real::built

#include "real/arrival.hpp"

#include <algorithm>
#include <array>
#include <string_view>

namespace real {
namespace {

constexpr int kSearch = 40;
constexpr int kLookNorthEast = -135;  // at the crossing
constexpr int kElbowRoom = 1;

// Nothing one would want to stand on or in: these are not full blocks, or they are part of a tree or a street's furniture.
constexpr std::array<std::string_view, 25> kNoGround{
    "water", "lava", "leaves", "log", "cactus", "campfire", "rail", "slab", "stairs", "fence", "wall", "glass", "lantern", "sign", "carpet",
    "flower", "grass[", "tall_grass", "fern", "bars", "chain", "trapdoor", "banner", "rod", "button"};

// The height of a player's feet on top of this column, if its highest block is firm and full.
std::optional<int> standing(const World& world, int x, int z) {
    int y = world.top() - 1;
    while (y >= world.bottom() && world.get(x, y, z) == air) {
        --y;
    }
    if (y < world.bottom()) {
        return std::nullopt;
    }
    const std::string_view block = world.palette().states()[world.get(x, y, z)];
    const bool firm = std::ranges::none_of(kNoGround, [&](std::string_view word) { return block.contains(word); });
    return firm ? std::optional(y + 1) : std::nullopt;
}

}  // namespace

std::optional<Arrival> arrival_in(const World& world) {
    if (!world.inside(kArrivalX, world.bottom(), kArrivalZ)) {
        return std::nullopt;
    }
    std::optional<Arrival> best;
    int least = 0;
    for (int z = kArrivalZ - kSearch; z <= kArrivalZ + kSearch; ++z) {
        for (int x = kArrivalX - kSearch; x <= kArrivalX + kSearch; ++x) {
            const int far = (x - kArrivalX) * (x - kArrivalX) + (z - kArrivalZ) * (z - kArrivalZ);
            if (best && far >= least) {
                continue;
            }
            const auto feet = standing(world, x, z);
            bool level = feet.has_value();
            for (int dz = -kElbowRoom; level && dz <= kElbowRoom; ++dz) {
                for (int dx = -kElbowRoom; level && dx <= kElbowRoom; ++dx) {
                    level = standing(world, x + dx, z + dz) == feet;
                }
            }
            if (level) {
                best = Arrival{{x, *feet, z}, kLookNorthEast};
                least = far;
            }
        }
    }
    return best;
}

}  // namespace real

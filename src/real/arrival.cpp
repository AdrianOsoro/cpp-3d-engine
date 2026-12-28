#include "real/arrival.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace real {
namespace {

constexpr int kSearch = 40;
constexpr int kLookAtStation = 35;  // south-west, over the crossing
constexpr int kElbowRoom = 1;
constexpr float kOffTheGround = 2;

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

bool carries_traffic(WayKind kind) { return kind <= WayKind::laneway || kind == WayKind::tram || kind == WayKind::train; }

double distance(Metres p, Metres a, Metres b) {
    const double dx = b.x - a.x, dz = b.z - a.z, length = dx * dx + dz * dz;
    const double t = length > 0 ? std::clamp(((p.x - a.x) * dx + (p.z - a.z) * dz) / length, 0.0, 1.0) : 0;
    return std::hypot(p.x - a.x - t * dx, p.z - a.z - t * dz);
}

bool in_traffic(const Tile& tile, int x, int z) {
    const Metres here{x + 0.5, z + 0.5};
    return std::ranges::any_of(tile.ways, [&](const Way& way) {
        if (!carries_traffic(way.kind)) {
            return false;
        }
        for (std::size_t i = 1; i < way.points.size(); ++i) {
            if (distance(here, way.points[i - 1], way.points[i]) < way.width / 2.0 + kElbowRoom) {
                return true;
            }
        }
        return false;
    });
}

}  // namespace

std::optional<Arrival> arrival_in(const World& world, const Tile& tile) {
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
            if (!feet || std::abs(static_cast<float>(*feet - 1 - kSea) - tile.height(x, z)) > kOffTheGround) {
                continue;  // a roof, or an awning over the footpath
            }
            bool level = !in_traffic(tile, x, z);
            for (int dz = -kElbowRoom; level && dz <= kElbowRoom; ++dz) {
                for (int dx = -kElbowRoom; level && dx <= kElbowRoom; ++dx) {
                    level = standing(world, x + dx, z + dz) == feet;
                }
            }
            if (level) {
                best = Arrival{{x, *feet, z}, kLookAtStation};
                least = far;
            }
        }
    }
    return best;
}

}  // namespace real

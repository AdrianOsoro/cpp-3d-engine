// Big modern shops of the country towns, such as supermarkets and hardware stores: a band of colour along the front, a porch over
// the doors, trolleys beside them and a paved way out to the footpath or the car park.
#include <algorithm>
#include <array>
#include <cmath>

#include "core/noise.hpp"
#include "real/country.hpp"

namespace real::built {

namespace {

constexpr int kReach = 9;  // both regions of a border build a house whose parts stick out this far, no further
constexpr int kPorchHalf = 4, kPorchDeep = 3, kPorchHigh = 5;

bool is_street_side(const Job& j, int x, int z) { return j.field.street(x, z) < 0.5F; }

void band(Job& j, BlockId colour) {
    constexpr int kBand = 2;
    for (const WallSpot& s : j.shape.walls) {
        if (s.face != j.front || !j.mine(s.x, s.z)) {
            continue;
        }
        for (int h = j.deck() - kBand + 1; h <= j.deck(); ++h) {
            j.world.set(s.x, j.base + h, s.z, colour);
        }
    }
}

void porch(Job& j, const WallSpot& door, BlockId colour) {
    const BlockId roof = j.id("white_concrete"), post = j.id("light_gray_concrete"), lamp = j.id("sea_lantern");
    for (const WallSpot& s : j.shape.walls) {
        const int side = std::abs(s.i - door.i);
        if (s.face != door.face || side > kPorchHalf) {
            continue;
        }
        for (int n = 1; n <= kPorchDeep; ++n) {
            const int x = s.x + n * dx(s.out), z = s.z + n * dz(s.out);
            if (is_street_side(j, x, z)) {
                break;
            }
            const bool last = n == kPorchDeep, corner = last && side == kPorchHalf;
            j.jut(x, kPorchHigh, z, last ? colour : n == 2 && side % 3 == 0 ? lamp : roof);
            if (last) {
                j.jut(x, kPorchHigh + 1, z, colour);
            }
            for (int h = ground_y(j.tile, x, z) - j.base + 1; corner && h < kPorchHigh; ++h) {
                j.jut(x, h, z, post, true);
            }
        }
    }
}

// Two rows of trolleys between rails, along the wall where the porch ends.
void trolleys(Job& j, const WallSpot& door) {
    constexpr int kFrom = kPorchHalf + 2, kLong = 5;
    const BlockId rail = j.id("iron_bars"), trolley = j.id("light_gray_carpet"), cage = j.id("iron_trapdoor[facing=north,half=bottom,open=false,powered=false,waterlogged=false]");
    for (const WallSpot& s : j.shape.walls) {
        const int along = s.i - door.i - kFrom;
        if (s.face != door.face || along < 0 || along >= kLong) {
            continue;
        }
        for (int n = 1; n <= 2; ++n) {
            const int x = s.x + n * dx(s.out), z = s.z + n * dz(s.out), h = ground_y(j.tile, x, z) - j.base + 1;
            if (is_street_side(j, x, z) || h > 1) {
                break;
            }
            const bool end = along == 0 || along == kLong - 1;
            j.jut(x, h, z, n == 2 || end ? rail : cage, true);
            if (n == 1 && !end) {
                j.jut(x, h + 1, z, trolley, true);
            }
        }
    }
}

// Paving instead of lawn from the doors outward.
void way_out(Job& j, const WallSpot& door) {
    const BlockId grass = j.id("grass_block[snowy=false]"), stone = j.id("smooth_stone");
    for (const WallSpot& s : j.shape.walls) {
        if (s.face != door.face || std::abs(s.i - door.i) > kPorchHalf) {
            continue;
        }
        for (int n = 1; n <= kReach; ++n) {
            const int x = s.x + n * dx(s.out), z = s.z + n * dz(s.out), y = ground_y(j.tile, x, z);
            if (!j.mine(x, z) || j.field.owner(x, z) != -1 || j.world.get(x, y, z) != grass) {
                continue;
            }
            j.world.set(x, y, z, stone);
            if (const std::string_view above = j.world.state(j.world.get(x, y + 1, z)); above.contains("grass") || above.contains("fern") || above.contains("bush") || above.contains("leaves")) {
                j.world.set(x, y + 1, z, air);
            }
        }
    }
}

}  // namespace

void crown_store(Job& j) {
    constexpr int kLow = 5;
    if (j.look.style != Style::big_box || !j.look.shops || j.look.use_ground == Use::mall || j.door < 0 || j.deck() <= kLow) {
        return;
    }
    static constexpr std::array<std::string_view, 6> kColours{"red_concrete", "green_concrete", "blue_concrete", "orange_concrete", "cyan_concrete", "gray_concrete"};
    const BlockId colour = j.id(kColours[hash_at(j.seed, 23, 1, 3) % kColours.size()]);
    const WallSpot& door = j.shape.walls[static_cast<std::size_t>(j.door)];
    band(j, colour);
    way_out(j, door);
    if (j.deck() > kPorchHigh + 1) {
        porch(j, door, colour);
        trolleys(j, door);
    }
}

}  // namespace real::built

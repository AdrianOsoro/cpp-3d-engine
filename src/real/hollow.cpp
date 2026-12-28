#include "real/hollow.hpp"

#include <algorithm>
#include <vector>

namespace real {

void hollow_out(World& world) {
    const BlockId stone = world.id("stone"), bedrock = world.id("bedrock");
    // Nothing above the highest rock and its crust matters; over a city that is most of the grid.
    int high = 0;
    for (int y = world.top() - 1; y >= world.bottom() && high == 0; --y) {
        for (int z = world.z0(); z < world.z0() + region_size && high == 0; ++z) {
            for (int x = world.x0(); x < world.x0() + region_size; ++x) {
                if (world.get(x, y, z) == stone) {
                    high = std::min(y + kCrust + 1, world.top()) - world.bottom();
                    break;
                }
            }
        }
    }
    constexpr auto kSide = static_cast<std::size_t>(region_size);
    // What is neither stone nor bedrock is kept, and so is everything up to kCrust away from it. Three
    // passes, one along each axis, make a cube of kCrust round every such cell.
    const auto levels = static_cast<std::size_t>(high);
    std::vector<std::uint8_t> kept(levels * kSide * kSide);
    const auto at = [&](std::size_t x, std::size_t y, std::size_t z) { return (y * kSide + z) * kSide + x; };
    for (std::size_t y = 0; y < levels; ++y) {
        for (std::size_t z = 0; z < kSide; ++z) {
            for (std::size_t x = 0; x < kSide; ++x) {
                const BlockId id = world.get(world.x0() + static_cast<int>(x), world.bottom() + static_cast<int>(y), world.z0() + static_cast<int>(z));
                kept[at(x, y, z)] = id != stone && id != bedrock ? 1 : 0;
            }
        }
    }
    const auto spread = [&](std::size_t count, std::size_t step, std::size_t first) {
        int since = kCrust + 1;  // steps since the last kept cell, looking back
        std::vector<std::uint8_t> line(count);
        for (std::size_t i = 0; i < count; ++i) {
            line[i] = kept[first + i * step];
        }
        const auto look = [&](std::size_t i) {
            since = line[i] != 0 ? 0 : since + 1;
            if (since <= kCrust) {
                kept[first + i * step] = 1;
            }
        };
        for (std::size_t i = 0; i < count; ++i) {
            look(i);
        }
        since = kCrust + 1;
        for (std::size_t i = count; i-- > 0;) {
            look(i);
        }
    };
    for (std::size_t y = 0; y < levels; ++y) {
        for (std::size_t z = 0; z < kSide; ++z) {
            spread(kSide, 1, at(0, y, z));
        }
        for (std::size_t x = 0; x < kSide; ++x) {
            spread(kSide, kSide, at(x, y, 0));
        }
    }
    for (std::size_t z = 0; z < kSide; ++z) {
        for (std::size_t x = 0; x < kSide; ++x) {
            spread(levels, kSide * kSide, at(x, 0, z));
        }
    }
    for (std::size_t y = 1; y < levels; ++y) {
        for (std::size_t z = 1; z + 1 < kSide; ++z) {
            for (std::size_t x = 1; x + 1 < kSide; ++x) {
                if (kept[at(x, y, z)] == 0) {
                    world.set(world.x0() + static_cast<int>(x), world.bottom() + static_cast<int>(y), world.z0() + static_cast<int>(z), air);
                }
            }
        }
    }
}

}  // namespace real

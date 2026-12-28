#include "real/hollow.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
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
    // What is neither stone nor bedrock is kept, and so is everything up to kCrust away from it. One bit a block, so that
    // a whole row along x is spread at once; three passes, one along each axis, make a cube round every such block.
    constexpr auto kSide = static_cast<std::size_t>(region_size);
    using Row = std::array<std::uint64_t, kSide / 64>;
    const auto levels = static_cast<std::size_t>(high);
    std::vector<Row> kept(levels * kSide);
    const Vec3 sections = world.grid().sections();
    for (int sz = 0; sz < sections.z; ++sz) {
        for (int sx = 0; sx < sections.x; ++sx) {
            for (int sy = 0; sy * 16 < high; ++sy) {
                const ConstSection cells = world.grid().section(sx, sy, sz);
                for (std::size_t line = 0; line < 256; ++line) {
                    const std::size_t y = static_cast<std::size_t>(sy) * 16 + line / 16, z = static_cast<std::size_t>(sz) * 16 + line % 16;
                    if (y >= levels) {
                        break;
                    }
                    std::uint64_t bits = 0;
                    for (std::size_t x = 0; x < 16; ++x) {
                        const BlockId id = cells[line * 16 + x];
                        bits |= static_cast<std::uint64_t>(id != stone && id != bedrock) << x;
                    }
                    kept[y * kSide + z][static_cast<std::size_t>(sx) / 4] |= bits << (static_cast<std::size_t>(sx) % 4 * 16);
                }
            }
        }
    }
    // What is spread by r already becomes r + step wide by adding itself moved by step both ways. A longer step than r + 1
    // would leave gaps at the rim, where one half of the spread is cut off.
    const auto in_steps = [](const auto& spread_by) {
        for (int reached = 0; reached < kCrust;) {
            const int step = std::min(reached + 1, kCrust - reached);
            spread_by(static_cast<std::size_t>(step));
            reached += step;
        }
    };
    in_steps([&](std::size_t step) {
        for (Row& row : kept) {
            const Row old = row;
            for (std::size_t i = 0; i < row.size(); ++i) {
                row[i] |= old[i] << step | old[i] >> step;
                row[i] |= i > 0 ? old[i - 1] >> (64 - step) : 0;
                row[i] |= i + 1 < row.size() ? old[i + 1] << (64 - step) : 0;
            }
        }
    });
    std::vector<Row> old;
    const auto add = [](Row& to, const Row& from) {
        for (std::size_t i = 0; i < to.size(); ++i) {
            to[i] |= from[i];
        }
    };
    in_steps([&](std::size_t step) {
        old = kept;
        for (std::size_t y = 0; y < levels; ++y) {
            for (std::size_t z = 0; z < kSide; ++z) {
                if (z >= step) {
                    add(kept[y * kSide + z], old[y * kSide + z - step]);
                }
                if (z + step < kSide) {
                    add(kept[y * kSide + z], old[y * kSide + z + step]);
                }
            }
        }
    });
    in_steps([&](std::size_t step) {
        old = kept;
        for (std::size_t i = 0; i < kept.size(); ++i) {
            if (i >= step * kSide) {
                add(kept[i], old[i - step * kSide]);
            }
            if (i + step * kSide < kept.size()) {
                add(kept[i], old[i + step * kSide]);
            }
        }
    });
    for (std::size_t y = 1; y < levels; ++y) {
        for (std::size_t z = 1; z + 1 < kSide; ++z) {
            for (std::size_t x = 1; x + 1 < kSide; ++x) {
                if ((kept[y * kSide + z][x / 64] >> (x % 64) & 1) == 0) {
                    world.set(world.x0() + static_cast<int>(x), world.bottom() + static_cast<int>(y), world.z0() + static_cast<int>(z), air);
                }
            }
        }
    }
}

}  // namespace real

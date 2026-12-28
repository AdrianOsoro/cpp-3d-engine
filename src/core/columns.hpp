// Visits only the blocks somebody is interested in. Most of a region is empty sky and plain rock, so sections without any
// such block are found first, in one fast pass, and then skipped.
#pragma once

#include <cstddef>
#include <vector>

#include "core/world.hpp"

// Calls visit(x, y, z, id) for every block whose id is marked in `wanted`, column by column from north-west to south-east
// and each column from the bottom up. Air and ids beyond the end of `wanted` are never visited. The visitor may change the
// block it is given; blocks it changes further on are visited as they are by then, unless their section had no wanted block.
template <typename Visit>
void each_column_block(const World& world, const std::vector<bool>& wanted, Visit visit) {
    const Grid& grid = world.grid();
    const Vec3 count = grid.sections();
    std::vector<unsigned char> table(wanted.begin(), wanted.end());
    if (!table.empty()) {
        table[air] = 0;
    }
    std::vector<unsigned char> holds_any(static_cast<std::size_t>(count.x) * static_cast<std::size_t>(count.y));
    for (int sz = 0; sz < count.z; ++sz) {
        for (int sx = 0; sx < count.x; ++sx) {
            for (int sy = 0; sy < count.y; ++sy) {
                const ConstSection cells = grid.section(sx, sy, sz);
                BlockId together = 0;
                for (const BlockId id : cells) {
                    together |= id;
                }
                bool any = false;
                if (together != air) {
                    // Runs of one block are common, so the table is asked only where the block changes.
                    BlockId last = air;
                    for (const BlockId id : cells) {
                        if (id != last) {
                            last = id;
                            if (id < table.size() && table[id] != 0) {
                                any = true;
                                break;
                            }
                        }
                    }
                }
                holds_any[static_cast<std::size_t>(sx * count.y + sy)] = any ? 1 : 0;
            }
        }
        for (int z = 0; z < section_edge; ++z) {
            for (int x = 0; x < count.x * section_edge; ++x) {
                for (int sy = 0; sy < count.y; ++sy) {
                    if (holds_any[static_cast<std::size_t>((x >> 4) * count.y + sy)] == 0) {
                        continue;
                    }
                    const ConstSection cells = grid.section(x >> 4, sy, sz);
                    for (int y = 0; y < section_edge; ++y) {
                        const BlockId id = cells[static_cast<std::size_t>(y << 8 | z << 4 | (x & 15))];
                        if (id < table.size() && table[id] != 0) {
                            visit(world.x0() + x, bottom_y + sy * section_edge + y, world.z0() + sz * section_edge + z, id);
                        }
                    }
                }
            }
        }
    }
}

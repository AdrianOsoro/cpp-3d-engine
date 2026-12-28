#include "core/grid.hpp"

#include <algorithm>

#include "check.hpp"
#include "core/palette.hpp"

int main() {
    Palette palette;
    const BlockId stone = palette.add("minecraft:stone");
    CHECK(stone == 1);
    CHECK(palette.add("minecraft:stone") == stone);
    CHECK(palette.add("minecraft:air") == air);
    CHECK(palette.states().size() == 2);

    // Every cell has its own storage, and sections see the cells they should.
    Grid grid({2, 3, 2}, {-1, 4, 0});
    const Vec3 size = grid.size();
    CHECK((size == Vec3{32, 48, 32}));
    for (int y = 0; y < size.y; ++y) {
        for (int z = 0; z < size.z; ++z) {
            for (int x = 0; x < size.x; ++x) {
                CHECK(grid.at(x, y, z) == air);
                grid.at(x, y, z) = static_cast<BlockId>(x + size.x * (z + size.z * y));
            }
        }
    }
    CHECK(grid.at(31, 47, 31) == 32 * 32 * 48 - 1);
    CHECK(grid.section(1, 2, 0)[(3 << 8) | (4 << 4) | 5] == grid.at(16 + 5, 32 + 3, 4));
    CHECK(!grid.contains(32, 0, 0) && !grid.contains(0, -1, 0) && grid.contains(31, 47, 31));
}

#include "net/send_grid.hpp"

#include <algorithm>

namespace {

template <typename Visit>
void for_each_section(const Grid& grid, Visit visit) {
    const Vec3 count = grid.sections();
    const Vec3 origin = grid.origin_section();
    for (int z = 0; z < count.z; ++z) {
        for (int x = 0; x < count.x; ++x) {
            for (int y = 0; y < count.y; ++y) {
                visit(Vec3{origin.x + x, origin.y + y, origin.z + z}, grid.section(x, y, z));
            }
        }
    }
}

bool all_are(ConstSection cells, BlockId block) {
    return std::ranges::all_of(cells, [block](BlockId cell) { return cell == block; });
}

}  // namespace

BuildResult send_grid(Bridge& bridge, const Palette& palette, const Grid& grid, EmptySections empty) {
    bridge.define_palette(palette.states());
    for_each_section(grid, [&](Vec3 position, ConstSection cells) {
        if (all_are(cells, untouched) || (empty == EmptySections::skip && all_are(cells, air))) {
            return;
        }
        bridge.set_section(position, cells);
    });
    return bridge.finish();
}

std::size_t count_differences(Bridge& bridge, const Grid& grid) {
    std::size_t differences = 0;
    for_each_section(grid, [&](Vec3 position, ConstSection expected) {
        const auto actual = bridge.get_section(position);
        for (std::size_t i = 0; i < section_cells; ++i) {
            differences += expected[i] != untouched && expected[i] != actual[i];
        }
    });
    return differences;
}

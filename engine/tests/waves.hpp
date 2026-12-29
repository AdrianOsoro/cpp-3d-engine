// Something small to draw, for tests that only need that there is something: cells of two kinds, up and down in waves.
#pragma once

#include <array>
#include <vector>

#include "engine/platform/screen.hpp"
#include "engine/view/level_cells.hpp"

namespace engine {

inline Mesh a_mesh(int width) {
    std::vector<Look> looks(3);
    looks[0].empty = true;
    looks[1].material.fill(1);
    looks[2].material.fill(2);
    looks[2].layer = Layer::see_through;
    Cells cells{};
    for (int x = 0; x < width; ++x) {
        for (int z = 0; z < width; ++z) {
            cells[cell_index(x, (x + z) % 5, z)] = static_cast<CellId>(1 + (x * 7 + z) % 2);
        }
    }
    const PackedSection nothing;
    std::array<const PackedSection*, 6> around{};
    around.fill(&nothing);
    return mesh_section(LookTable(looks), PackedSection::pack(cells), around);
}
inline const std::vector<Material> kMaterials{{}, {0.3F, 0.3F, 0.3F}, {0.2F, 0.3F, 0.5F, 0.4F}};

}  // namespace engine

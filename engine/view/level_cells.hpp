// The cells of one region at one level of detail, and what is made of them: the next coarser level, and meshes.
#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/voxel/light.hpp"
#include "engine/voxel/looks.hpp"
#include "engine/voxel/mesh.hpp"
#include "engine/voxel/region_file.hpp"

namespace engine {

// Level 0 has cells of one metre, each level above cells twice as wide. Section p of a level covers the metres from
// p * (32 << level).
inline constexpr int kLevels = 5;
inline constexpr std::array<Int3, 6> kSideSteps{{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};  // by Side

struct LevelCells {
    Box3 box;  // in sections of this level
    std::vector<PackedSection> sections;
    std::vector<PackedSection> light;  // of each section (voxel/light.hpp), as far as this region alone tells

    // Outside the region too: over it is only sky, and nothing is known beside and under it.
    const PackedSection& at(Int3 place) const;
    const PackedSection& light_at(Int3 place) const;
    std::size_t bytes() const;
};

// `looks` is always the table of the level's own cells: the near one at level 0, that of far_looks() at the others.
LevelCells finest_level(const Region& region, const LookTable& looks, Jobs& jobs);

// Fills one eighth of the coarse section from a fine one; `corner` has 0 or 1 for x, y and z. Of two by two by two cells,
// four must be filled for the coarse cell to be: so a wall one cell thick stays, and a lamp post goes. The upper cells count
// twice in the choice of material, because the ground is mostly seen from above. `far` is made from far_looks().
void halve(const LookTable& far, CellsView fine, Int3 corner, CellsSpan coarse);

Box3 coarser_box(const Box3& fine);
LevelCells coarser_level(const LevelCells& fine, const LookTable& looks, const LookTable& far, Jobs& jobs);

// The light in `box` with all that is known around it: starts from the light that each region has on its own, and adds what
// crosses the borders between regions.
std::vector<PackedSection> mended_light(const LookTable& looks, const SectionAt& cells, const SectionAt& light, Box3 box, int top, int level, Jobs& jobs);

// The mesh of one section, given the cells and the light of everything around it.
Mesh mesh_section(const LookTable& looks, const SectionAt& cells, const SectionAt& light, Int3 place, int level);

}  // namespace engine

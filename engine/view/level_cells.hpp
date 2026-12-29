// The cells of one region at one level of detail, and what is made of them: the next coarser level, and meshes.
#pragma once

#include <array>
#include <cstddef>
#include <vector>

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

    // Outside the region too: over it is only sky, and nothing is known beside and under it.
    const PackedSection& at(Int3 place) const;
    std::size_t bytes() const;
};

LevelCells finest_level(const Region& region);

// Fills one eighth of the coarse section from a fine one; `corner` has 0 or 1 for x, y and z. Of two by two by two cells,
// four must be filled for the coarse cell to be: so a wall one cell thick stays, and a lamp post goes. The upper cells count
// twice in the choice of material, because the ground is mostly seen from above. `far` is made from far_looks().
void halve(const LookTable& far, CellsView fine, Int3 corner, CellsSpan coarse);

// One section of the next coarser level.
PackedSection coarser_section(const LevelCells& fine, const LookTable& far, Int3 place);
Box3 coarser_box(const Box3& fine);
LevelCells coarser_level(const LevelCells& fine, const LookTable& far);

// A section and the 26 that touch it, those at its edges and corners too: they shade its outermost faces. Number i lies at
// kBlockSteps[i] from the middle one.
inline constexpr std::size_t kBlock = 27, kMiddle = 13;
inline constexpr std::array<Int3, kBlock> kBlockSteps = [] {
    std::array<Int3, kBlock> steps{};
    for (int i = 0; i < static_cast<int>(kBlock); ++i) {
        steps[static_cast<std::size_t>(i)] = {i % 3 - 1, i / 9 - 1, i / 3 % 3 - 1};
    }
    return steps;
}();
using SectionBlock = std::array<const PackedSection*, kBlock>;  // nullptr where nothing is known

// The mesh of the one in the middle, which must be there.
Mesh mesh_section(const LookTable& looks, const SectionBlock& block);

}  // namespace engine

// A region at five levels of detail. Level 0 has cells of one metre; each level above has cells twice as wide, so that its
// sections cover eight times the space with about a quarter of the rectangles. A skyline ten kilometres away then costs
// little, because one section of level 4 stands for 512 x 512 x 512 metres.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/view/camera.hpp"
#include "engine/voxel/mesh.hpp"
#include "engine/voxel/region_file.hpp"

namespace engine {

inline constexpr int kLevels = 5;

// Fills one eighth of the coarse section from a fine one; `corner` has 0 or 1 for x, y and z. Of two by two by two cells,
// four must be filled for the coarse cell to be: so a wall one cell thick stays, and a lamp post goes. The upper cells count
// twice in the choice of material, because the ground is mostly seen from above. `far` is made from far_looks().
void halve(const LookTable& far, CellsView fine, Int3 corner, CellsSpan coarse);

class Levels {
public:
    struct Level {
        Box3 box;  // sections are counted in sizes of this level: section p covers the cells from p * (32 << level)
        std::vector<PackedSection> sections;
        std::vector<Mesh> meshes;
        std::vector<std::uint8_t> something;  // 1 if this section, or a finer one within it, has anything to draw
    };

    Levels(const Region& region, const LookTable& near, const LookTable& far, Jobs& jobs);
    const Level& level(int i) const { return levels_[static_cast<std::size_t>(i)]; }

private:
    void mesh_all(Level& level, const LookTable& looks, int bottom, Jobs& jobs);

    std::array<Level, kLevels> levels_;
};

struct Chosen {
    int level = 0;
    Int3 section;             // in sizes of its level
    std::uint8_t skirts = 0;  // a bit for each Side where the neighbour is not drawn at the same level
    float distance = 0;       // from the eye to its nearest point
};

struct ChooseRules {
    double full_detail = 256;  // metres; up to here everything is drawn at level 0, up to twice as far at level 1, and so on
    bool leave_out_unseen = true;
};

// What has to be drawn for this camera, nearest first. Every place in view is covered exactly once.
void choose_sections(const Levels& levels, const Camera& camera, const ChooseRules& rules, std::vector<Chosen>& chosen);

}  // namespace engine

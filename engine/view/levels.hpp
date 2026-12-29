// A region at five levels of detail. Level 0 has cells of one metre; each level above has cells twice as wide, so that its
// sections cover eight times the space with about a quarter of the rectangles. A skyline ten kilometres away then costs
// little, because one section of level 4 stands for 512 x 512 x 512 metres. This keeps everything at once, for tools and
// tests; a game loads round the player with a WorldLoader (world_loader.hpp).
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/view/camera.hpp"
#include "engine/view/level_cells.hpp"

namespace engine {

class Levels {
public:
    struct Level {
        LevelCells cells;
        std::vector<Mesh> meshes;
        std::vector<std::uint8_t> something;  // 1 if this section, or a finer one within it, has anything to draw
    };

    Levels(const Region& region, const LookTable& near, const LookTable& far, Jobs& jobs);
    const Level& level(int i) const { return levels_[static_cast<std::size_t>(i)]; }

private:
    static void mesh_all(Level& level, LevelCells cells, const LookTable& looks, int number, Jobs& jobs);

    std::array<Level, kLevels> levels_;
};

struct Chosen {
    int level = 0;
    Int3 section;             // in sizes of its level
    std::uint8_t skirts = 0;  // a bit for each Side where the neighbour is not drawn at the same level
    float distance = 0;       // from the eye to its nearest point
    bool rooms = false;       // draw its closed rooms too
};

struct ChooseRules {
    double full_detail = 256;  // metres; up to here everything is drawn at level 0, up to twice as far at level 1, and so on
    bool leave_out_unseen = true;
    double rooms = 48;  // metres: how near the eye must be to a room or its window (see rooms.hpp)
};

// What has to be drawn for this camera, nearest first. Every place in view is covered exactly once.
void choose_sections(const Levels& levels, const Camera& camera, const ChooseRules& rules, std::vector<Chosen>& chosen);

}  // namespace engine

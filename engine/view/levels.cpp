#include "engine/view/levels.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace engine {

Levels::Levels(const Region& region, const LookTable& near, const LookTable& far, Jobs& jobs) {
    LevelCells cells = finest_level(region);
    cells.waters = std::make_shared<const WaterTops>(cells, near);
    mesh_all(0, std::move(cells), near, jobs);
    for (std::size_t i = 1; i < kLevels; ++i) {
        const LevelCells& fine = levels_[i - 1].cells;
        Level& level = levels_[i];
        cells.box = coarser_box(fine.box);
        cells.waters = fine.waters;
        cells.sections.assign(cells.box.size(), PackedSection());
        jobs.for_each(cells.box.size(), [&](std::size_t at) { cells.sections[at] = coarser_section(fine, far, cells.box.place(at)); });
        mesh_all(i, std::move(cells), far, jobs);
        for (std::size_t at = 0; at < fine.box.size(); ++at) {
            level.something[level.cells.box.index(floor_div(fine.box.place(at), 2))] |= levels_[i - 1].something[at];
        }
    }
}

void Levels::mesh_all(std::size_t i, LevelCells cells, const LookTable& looks, Jobs& jobs) {
    Level& level = levels_[i];
    level.cells = std::move(cells);
    const Box3& box = level.cells.box;
    level.meshes.resize(box.size());
    level.something.assign(box.size(), 0);
    jobs.for_each(box.size(), [&](std::size_t at) {
        std::array<const PackedSection*, 6> around{};
        for (std::size_t side = 0; side < 6; ++side) {
            around[side] = &level.cells.at(box.place(at) + kSideSteps[side]);
        }
        level.meshes[at] = mesh_section(looks, level.cells.sections[at], around);
        level.cells.waters->lay(level.meshes[at], box.place(at), static_cast<int>(i));
        level.something[at] = level.meshes[at].empty() ? 0 : 1;
    });
}

void choose_sections(const Levels& levels, const Camera& camera, const ChooseRules& rules, std::vector<Chosen>& chosen) {
    chosen.clear();
    const auto visit = [&](const auto& self, int i, Int3 section) -> void {
        const Levels::Level& level = levels.level(i);
        if (!level.cells.box.contains(section) || level.something[level.cells.box.index(section)] == 0) {
            return;
        }
        const double size = kSectionEdge << i;
        const Place corner{section.x * size, section.y * size, section.z * size};
        const Vec3 low = corner - camera.eye, high = Place{corner.x + size, corner.y + size, corner.z + size} - camera.eye;
        if (rules.leave_out_unseen && !camera.sees(low, high)) {
            return;
        }
        const auto gap = [](float a, float b) { return std::max({a, -b, 0.0F}); };
        const float distance = std::hypot(gap(low.x, high.x), gap(low.y, high.y), gap(low.z, high.z));
        if (i > 0 && distance < rules.full_detail * (1 << (i - 1))) {
            for (int part = 0; part < 8; ++part) {
                self(self, i - 1, section * 2 + Int3{part & 1, part >> 2, part >> 1 & 1});
            }
            return;
        }
        if (!level.meshes[level.cells.box.index(section)].empty()) {
            chosen.push_back({i, section, 0, distance});
        }
    };
    const Box3& top = levels.level(kLevels - 1).cells.box;
    for (std::size_t at = 0; at < top.size(); ++at) {
        visit(visit, kLevels - 1, top.place(at));
    }

    // Look up each neighbour in a sorted list. One that is out of view or empty counts as missing: the skirt is then drawn
    // for nothing, which harms no one.
    const auto by_place = [](const Chosen& c) { return std::tuple(c.level, c.section); };
    std::ranges::sort(chosen, {}, by_place);
    for (Chosen& one : chosen) {
        for (std::size_t side = 0; side < 6; ++side) {
            const std::tuple wanted(one.level, one.section + kSideSteps[side]);
            const bool beside = std::ranges::binary_search(chosen, wanted, {}, by_place);
            one.skirts |= static_cast<std::uint8_t>(beside ? 0U : 1U << side);
        }
    }
    std::ranges::sort(chosen, {}, [](const Chosen& c) { return std::tuple(c.distance, c.level, c.section); });
}

}  // namespace engine

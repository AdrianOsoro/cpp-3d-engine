#include "engine/view/levels.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

#include "engine/view/rooms.hpp"

namespace engine {

Levels::Levels(const Region& region, const LookTable& near, const LookTable& far, Jobs& jobs) {
    mesh_all(levels_[0], finest_level(region, near, jobs), near, 0, jobs);
    for (std::size_t i = 1; i < kLevels; ++i) {
        const LevelCells& fine = levels_[i - 1].cells;
        Level& level = levels_[i];
        mesh_all(level, coarser_level(fine, i == 1 ? near : far, far, jobs), far, static_cast<int>(i), jobs);
        for (std::size_t at = 0; at < fine.box.size(); ++at) {
            level.something[level.cells.box.index(floor_div(fine.box.place(at), 2))] |= levels_[i - 1].something[at];
        }
    }
}

void Levels::mesh_all(Level& level, LevelCells cells, const LookTable& looks, int number, Jobs& jobs) {
    level.cells = std::move(cells);
    const Box3& box = level.cells.box;
    level.meshes.resize(box.size());
    level.something.assign(box.size(), 0);
    const SectionAt cells_at = [&](Int3 p) -> const PackedSection& { return level.cells.at(p); }, light_at = [&](Int3 p) -> const PackedSection& { return level.cells.light_at(p); };
    jobs.for_each(box.size(), [&](std::size_t at) {
        level.meshes[at] = mesh_section(looks, cells_at, light_at, box.place(at), number);
        level.something[at] = level.meshes[at].empty() && level.meshes[at].open_sides == 0 ? 0 : 1;
    });
}

void choose_sections(const Levels& levels, const Camera& camera, const ChooseRules& rules, std::vector<Chosen>& chosen) {
    chosen.clear();
    thread_local std::vector<RoomSection> rooms;
    rooms.clear();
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
        const Mesh& mesh = level.meshes[level.cells.box.index(section)];
        if (!mesh.empty()) {
            chosen.push_back({i, section, 0, distance, false});
        }
        if (mesh.open_sides != 0 || mesh.count_in_rooms() != 0) {
            rooms.push_back({section, mesh.open_sides, distance, false});
        }
    };
    const Box3& top = levels.level(kLevels - 1).cells.box;
    for (std::size_t at = 0; at < top.size(); ++at) {
        visit(visit, kLevels - 1, top.place(at));
    }

    open_rooms(rooms, camera.eye, rules.rooms);

    // Look up each neighbour in a sorted list. One that is out of view or empty counts as missing: the skirt is then drawn
    // for nothing, which harms no one.
    const auto by_place = [](const Chosen& c) { return std::tuple(c.level, c.section); };
    std::ranges::sort(chosen, {}, by_place);
    for (Chosen& one : chosen) {
        const auto room = std::ranges::lower_bound(rooms, one.section, {}, &RoomSection::section);
        one.rooms = one.level == 0 && (room != rooms.end() && room->section == one.section ? room->open : static_cast<double>(one.distance) < rules.rooms);
        for (std::size_t side = 0; side < 6; ++side) {
            const std::tuple wanted(one.level, one.section + kSideSteps[side]);
            const bool beside = std::ranges::binary_search(chosen, wanted, {}, by_place);
            one.skirts |= static_cast<std::uint8_t>(beside ? 0U : 1U << side);
        }
    }
    std::ranges::sort(chosen, {}, [](const Chosen& c) { return std::tuple(c.distance, c.level, c.section); });
}

}  // namespace engine

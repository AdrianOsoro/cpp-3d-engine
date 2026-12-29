#include "engine/view/rooms.hpp"

#include <algorithm>
#include <vector>

#include "engine/view/level_cells.hpp"

namespace engine {

void open_rooms(std::span<RoomSection> sections, Place eye, double near) {
    std::ranges::sort(sections, {}, &RoomSection::section);
    std::vector<std::size_t> left;
    for (std::size_t i = 0; i < sections.size(); ++i) {
        sections[i].open = static_cast<double>(sections[i].distance) < near;
        if (sections[i].open) {
            left.push_back(i);
        }
    }
    while (!left.empty()) {
        const RoomSection from = sections[left.back()];
        left.pop_back();
        for (const Side side : kSides) {
            if ((from.open_sides >> index_of(side) & 1) == 0) {
                continue;
            }
            // A line of sight only ever leads away from the eye, so it crosses a border one way or the other, never both.
            const int axis = axis_of(side), here = axis == 0 ? from.section.x : axis == 1 ? from.section.y : from.section.z;
            const double at = axis == 0 ? eye.x : axis == 1 ? eye.y : eye.z, border = (here + (is_positive(side) ? 1 : 0)) * double{kSectionEdge};
            if (is_positive(side) ? at > border : at < border) {
                continue;
            }
            const auto next = std::ranges::lower_bound(sections, from.section + kSideSteps[index_of(side)], {}, &RoomSection::section);
            if (next != sections.end() && next->section == from.section + kSideSteps[index_of(side)] && !next->open) {
                next->open = true;
                left.push_back(static_cast<std::size_t>(next - sections.begin()));
            }
        }
    }
}

}  // namespace engine

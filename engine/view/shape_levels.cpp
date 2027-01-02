#include "engine/view/shape_levels.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace engine {

void must_fit(const ShapeLevels& levels, std::size_t corners) {
    const auto good = [](float metres, float least) { return metres >= least && std::isfinite(metres); };
    if (levels.levels.size() > kMostLevels || !std::ranges::all_of(levels.triangles, [&](std::uint32_t corner) { return corner < corners; })) {
        throw std::invalid_argument("a simpler level of a shape has corners that the shape has not, or there are too many levels");
    }
    std::size_t next = 0;
    ShapeLevel before;
    for (const ShapeLevel& one : levels.levels) {
        if (one.first != next || one.count % 3 != 0 || one.count > levels.triangles.size() - next || !good(one.error, before.error) || !good(one.seen, std::max(before.seen, one.error))) {
            throw std::invalid_argument("the simpler levels of a shape do not follow each other");
        }
        next += one.count, before = one;
    }
    if (next != levels.triangles.size() || !good(levels.half.x, 0) || !good(levels.half.y, 0) || !good(levels.half.z, 0) || !std::isfinite(dot(levels.middle, levels.middle))) {
        throw std::invalid_argument("the simpler levels of a shape say something else than they have");
    }
}

std::uint32_t level_for(std::span<const ShapeLevel> levels, float allowed, std::uint32_t before) {
    const auto until = [&](float most) { return static_cast<std::uint32_t>(std::ranges::partition_point(levels, [&](const ShapeLevel& one) { return one.seen <= most; }) - levels.begin()); };
    return std::max(until(allowed * (1 - kLevelMargin)), std::min(before, until(allowed)));
}

std::uint32_t level_for_shadow(std::span<const ShapeLevel> levels, float allowed) {
    return static_cast<std::uint32_t>(std::ranges::partition_point(levels, [&](const ShapeLevel& one) { return one.error <= allowed; }) - levels.begin());
}

}  // namespace engine

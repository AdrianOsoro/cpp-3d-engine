// How the ground finds those of its triangles that lie in a box. Only for the ground's own files: ground.cpp (how it is built, and what stops
// something fast) and ground_touch.cpp (where a body touches it).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "engine/rigid/ground.hpp"

namespace engine::rigid {

inline float length(Vec3 v) { return std::sqrt(dot(v, v)); }
inline Vec3 lowest(Vec3 a, Vec3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
inline Vec3 highest(Vec3 a, Vec3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
inline bool meet(Vec3 low_a, Vec3 high_a, Vec3 low_b, Vec3 high_b) {
    return low_a.x <= high_b.x && low_b.x <= high_a.x && low_a.y <= high_b.y && low_b.y <= high_a.y && low_a.z <= high_b.z && low_b.z <= high_a.z;
}

template <typename Action>
void Ground::near(Vec3 low, Vec3 high, const Action& action) const {
    if (nodes_.empty()) {
        return;
    }
    std::array<std::uint32_t, 64> open;  // each node halves what lies below it, so 64 are more than there can be
    std::size_t count = 0;
    open[count++] = 0;
    while (count > 0) {
        const Node& node = nodes_[open[--count]];
        if (!meet(node.low, node.high, low, high)) {
            continue;
        }
        if (node.count == 0) {
            open[count++] = node.first + 1;
            open[count++] = node.first;
            continue;
        }
        for (std::uint32_t i = node.first; i < node.first + node.count; ++i) {
            const auto& c = triangles_[i].corner;
            const Vec3 a = corners_[c[0]], b = corners_[c[1]], d = corners_[c[2]];
            if (meet(lowest(a, lowest(b, d)), highest(a, highest(b, d)), low, high)) {
                action(i);
            }
        }
    }
}

}  // namespace engine::rigid

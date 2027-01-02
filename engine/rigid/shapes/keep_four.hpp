// Of many points where two solids touch, the four that carry as well as all. Only for the files of rigid/ that find touches.
#pragma once

#include <cstddef>
#include <limits>
#include <span>
#include <utility>

#include "engine/rigid/shapes/touch.hpp"

namespace engine::rigid {

// The deepest, the one farthest from it, and the farthest to each side of the line between. They go to the front.
inline void keep_four(std::span<TouchPoint> p, int& count, Vec3 away) {
    if (count <= 4) {
        return;
    }
    const auto best = [&](int from, auto&& worth) {
        int at = from;
        float most = -std::numeric_limits<float>::infinity();
        for (int i = from; i < count; ++i) {
            if (const float w = worth(p[static_cast<std::size_t>(i)]); w > most) {
                most = w, at = i;
            }
        }
        std::swap(p[static_cast<std::size_t>(from)], p[static_cast<std::size_t>(at)]);
    };
    best(0, [](const TouchPoint& t) { return -t.gap; });
    best(1, [&](const TouchPoint& t) { const Vec3 d = t.on_a - p[0].on_a; return dot(d, d); });
    const Vec3 side = cross(p[1].on_a - p[0].on_a, away);
    best(2, [&](const TouchPoint& t) { return dot(t.on_a - p[0].on_a, side); });
    best(3, [&](const TouchPoint& t) { return -dot(t.on_a - p[0].on_a, side); });
    count = 4;
}

}  // namespace engine::rigid

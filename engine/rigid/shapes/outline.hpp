// The outline of a face, and what is left of it behind a plane; and the covered faces of a box. Only for the files of rigid/ that find touches.
#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "engine/base/maths.hpp"

namespace engine::rigid {

inline float& part(Vec3& v, std::size_t i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
inline float part(const Vec3& v, std::size_t i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }

struct Corner {
    Vec3 at;
    std::uint8_t in = 0, out = 0;  // the two lines that meet in it: 0..3 edges of its own face, from 4 on sides of the other
};
struct Outline {
    std::array<Corner, 8> corner;
    int count = 0;
    bool full = false;  // there was no room for a corner. One more with each cut, from at most four: that does not happen yet
};

// Keeps what lies behind the plane dot(normal, p) = limit (Sutherland and Hodgman, 1974).
inline Outline cut(const Outline& from, Vec3 normal, float limit, std::uint8_t line) {
    Outline to;
    to.full = from.full;
    for (int i = 0; i < from.count; ++i) {
        const Corner& a = from.corner[static_cast<std::size_t>(i)];
        const Corner& b = from.corner[static_cast<std::size_t>((i + 1) % from.count)];
        const float over_a = dot(normal, a.at) - limit, over_b = dot(normal, b.at) - limit;
        const auto put = [&](const Corner& corner) {
            if (to.count < static_cast<int>(to.corner.size())) {
                to.corner[static_cast<std::size_t>(to.count++)] = corner;
            } else {
                to.full = true;
            }
        };
        if (over_a <= 0) {
            put(a);
        }
        if ((over_a <= 0) != (over_b <= 0)) {
            const Vec3 at = a.at + (b.at - a.at) * (over_a / (over_a - over_b));
            put(over_a <= 0 ? Corner{at, a.out, line} : Corner{at, line, a.out});
        }
    }
    return to;
}

// Would `out`, which leads out of the box, lead through a covered face?
inline bool through_covered(const std::array<Vec3, 3>& axis, std::uint8_t covered, Vec3 out) {
    constexpr float kLevel = 0.01f;
    for (std::size_t i = 0; covered != 0 && i < 3; ++i) {
        const float along = dot(axis[i], out);
        const int face = (along > 0 ? 1 : 2) << (2 * i);
        if (std::abs(along) > kLevel && (covered & face) != 0) {
            return true;
        }
    }
    return false;
}

}  // namespace engine::rigid

// A direction in 13 bits, about two degrees exact: enough for light on a small box.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "engine/base/maths.hpp"

namespace engine {

// The sphere is pressed onto an octahedron and that is folded flat into a square: 7 bits along one side, 6 along the other.
// An even number of steps has a middle, so the six main directions stay exact.
inline constexpr float kStepsU = 126, kStepsV = 62;

constexpr float sign_of(float v) { return v < 0 ? -1.0F : 1.0F; }

inline std::uint32_t pack_direction(Vec3 d) {
    const float sum = std::abs(d.x) + std::abs(d.y) + std::abs(d.z);
    float u = d.x / sum, v = d.z / sum;
    if (d.y < 0) {
        const float folded = (1 - std::abs(v)) * sign_of(u);
        v = (1 - std::abs(u)) * sign_of(v);
        u = folded;
    }
    const auto steps = [](float value, float most) { return static_cast<std::uint32_t>(std::lround(std::clamp(value * 0.5F + 0.5F, 0.0F, 1.0F) * most)); };
    return steps(u, kStepsU) | steps(v, kStepsV) << 7;
}

inline Vec3 unpack_direction(std::uint32_t bits) {
    float u = static_cast<float>(bits & 0x7f) / kStepsU * 2 - 1, v = static_cast<float>(bits >> 7 & 0x3f) / kStepsV * 2 - 1;
    const float y = 1 - std::abs(u) - std::abs(v);
    if (y < 0) {
        const float unfolded = (1 - std::abs(v)) * sign_of(u);
        v = (1 - std::abs(u)) * sign_of(v);
        u = unfolded;
    }
    return unit({u, y, v});
}

}  // namespace engine

// Soft light and dark spots for pictures of what is not even: wet ground, bark.
#pragma once

#include <cmath>
#include <cstdint>

#include "engine/view/noise.hpp"

namespace lab {

inline float soft_step(float from, float to, float x) {
    const float part = (x - from) / (to - from), t = part < 0 ? 0 : part > 1 ? 1 : part;
    return t * t * (3 - 2 * t);
}

// From 0 to 1, so many spots across and down the picture, without a seam at its edges. `u` and `v` are from 0 to 1; each `kind` is another pattern.
inline float soft_spots(float u, float v, int across, int down, std::uint32_t kind) {
    const float x = u * static_cast<float>(across), y = v * static_cast<float>(down);
    const int i = static_cast<int>(x), j = static_cast<int>(y);
    const float a = soft_step(0, 1, x - static_cast<float>(i)), b = soft_step(0, 1, y - static_cast<float>(j));
    const auto at = [&](int dx, int dy) { return engine::chance((i + dx) % across, (j + dy) % down, kind); };
    return std::lerp(std::lerp(at(0, 0), at(1, 0), a), std::lerp(at(0, 1), at(1, 1), a), b);
}

}  // namespace lab

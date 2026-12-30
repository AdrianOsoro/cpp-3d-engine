// Chance for pictures that are worked out: the same on every computer.
#pragma once

#include <cstdint>

namespace engine {

// From 0 to 1, always the same for the same three numbers.
inline float chance(int x, int y, std::uint32_t kind) {
    std::uint32_t n = static_cast<std::uint32_t>(x) * 0x9e3779b1U ^ static_cast<std::uint32_t>(y) * 0x85ebca77U ^ kind * 0xc2b2ae3dU;
    n = (n ^ n >> 15) * 0x2c1b3c6dU;
    n = (n ^ n >> 12) * 0x297a2d39U;
    return static_cast<float>((n ^ n >> 15) >> 8) / 0x1p24F;
}

}  // namespace engine

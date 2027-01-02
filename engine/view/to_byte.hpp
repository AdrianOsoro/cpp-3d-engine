// A number becomes a byte.
#pragma once

#include <cstdint>

namespace engine {

// The nearest whole number, and the larger of two that are equally near: what std::lround says. That one is a call for each number; this the compiler does for
// many at once. `number` is from 0 to 255.
inline std::uint8_t nearest_byte(float number) {
    const int whole = static_cast<int>(number);
    return static_cast<std::uint8_t>(whole + (number - static_cast<float>(whole) >= 0.5F ? 1 : 0));
}

}  // namespace engine

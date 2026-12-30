// A picture made of numbers, before they are rounded to bytes, and the same half as large. What is on a surface needs it: its colours, and its relief.
#pragma once

#include <cstddef>
#include <vector>

namespace engine {

inline constexpr std::size_t kNumbersEach = 4;  // for each point

struct Numbers {
    int width, height;
    std::vector<float> all;
};
// Half as wide and high, rounded down, never less than 1. If a side is odd, each new point still takes its fair share of all old ones that it covers.
Numbers halved(const Numbers& from);

}  // namespace engine

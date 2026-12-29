// The slopes of small waves on water, as a square that fits on to itself on all sides, so one square covers a whole bay.
// Only slopes and no heights: the water stays as flat as it is, but it mirrors as if it had waves.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace engine {

struct Waves {
    static constexpr std::size_t kEdge = 256;
    // Slope towards east and south, -1 to 1 as -127 to 127, and the mean of their squares, which grows in the smaller pictures: far away
    // the waves are too small to be seen one by one, but they still make the mirror dull. The fourth number is not used.
    using Point = std::array<std::int8_t, 4>;
    std::vector<std::vector<Point>> levels;  // each half as wide as the one before, down to a single point
};

Waves make_waves();

}  // namespace engine

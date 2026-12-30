// Water as a game describes it, and its waves. Nothing here knows of blocks: a lake can be cells of a world, or one plain surface.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "engine/base/maths.hpp"

namespace engine {

struct Water {
    // What deep water sends back of the light that goes into it, as white paper sends back all of it: linear light. Even clear water is dark.
    float red = 0.02F, green = 0.05F, blue = 0.06F;
    float sees = 5;      // metres one sees into it: of what lies so far behind its surface, a tenth of the light arrives
    float rough = 0.1F;  // how steep its waves usually are. 0 is a mirror, 0.1 a river on a calm day, 0.2 the open sea in a fresh wind
    float wind_east = 2, wind_south = 1;  // metres a second. The waves run with it, and in none they stand still
    friend bool operator==(const Water&, const Water&) = default;
};
inline constexpr std::size_t kMostWaters = 8;  // of a painter. Material::water and WaterSurface::water count from 1

// A piece of water that is no part of any cells: a parallelogram, `along` and `across` from its corner. It is seen from the side
// that cross(along, across) points to; for a lake let `along` point south and `across` east, and that is up.
struct WaterSurface {
    Place corner;
    Vec3 along, across;
    std::uint8_t water = 1;
};

// The slopes of small waves, as a square that fits on to itself on all sides, so one square covers a whole bay. Only slopes and no
// heights: the water stays as flat as it is, but it mirrors as if it had waves.
struct WaveMap {
    static constexpr std::size_t kEdge = 256;
    static constexpr float kSteep = 0.22F;  // how steep they usually are in it (the root of the mean square)
    // Slope along the square's two edges, -1 to 1 as -127 to 127, and the mean of their squares. That grows in the smaller pictures:
    // far away the waves are too small to be seen one by one, but they still make the mirror dull. The fourth number is not used.
    using Point = std::array<std::int8_t, 4>;
    std::vector<std::vector<Point>> levels;  // each half as wide as the one before, down to a single point
};
WaveMap make_waves();  // the same on every computer

// Three sizes of waves lie over each other and run in three directions, so that nobody sees the square repeat.
inline constexpr std::size_t kWaveSizes = 3;
inline constexpr std::array<float, kWaveSizes> kWaveEdges{64, 16, 8};  // metres that one square covers
struct WavePlace {
    float east = 1, south = 0;    // the direction of the square's first edge; its second is a quarter turn to the right
    float first = 0, second = 0;  // where the eye lies in the square, 0 to 1
};
// Worked out in double, so that waves stay in their place far from the middle of the world and after days of play.
std::array<WavePlace, kWaveSizes> places_of_waves(const Water& water, Place eye, double seconds);

}  // namespace engine

// What makes one stretch of land unlike the next: beaches, cliffs, coves, sandbars, islands, mesas and canyons.
// Like the rest of the atlas these are functions of the place alone, so regions join without a seam.
#pragma once

#include <cstdint>

// Where the climates change over; between them the ground is mixed so that no hard line shows.
inline constexpr double kDryFrom = 0.6;
inline constexpr double kColdFrom = 0.4;
inline constexpr double kSavannaFrom = 0.545;  // dry grass and thorn trees from here to the desert

// 0 on a rocky shore, 1 on a wide sandy one.
double sandiness(std::uint64_t seed, double x, double z);

// Takes the plain height of the land and returns the finished one. `freedom` is 0 where nothing may change, which is
// how the capital and the level ground under cities stay as they are.
double shape_relief(std::uint64_t seed, double x, double z, double height, double warmth, double freedom);

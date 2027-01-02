// The net on which the ground is laid: only for land.cpp and land_mesh.cpp.
#pragma once

#include <algorithm>

#include "engine/tools/smooth_street/land.hpp"

namespace street {

// The net: along Flinders Street and along Swanston Street, in metres from the crossing.
inline constexpr double kWest = kNearWest, kEast = kNearEast, kNorth = kNearNorth, kSouth = kNearSouth;
inline constexpr double kBlock = 5;              // the height changes evenly within half a square of this size
inline constexpr int kInBlock = 4;
inline constexpr double kFine = kBlock / kInBlock;
inline constexpr int kAcross = static_cast<int>((kEast - kWest) / kFine), kDown = static_cast<int>((kSouth - kNorth) / kFine);
inline constexpr int kBlocksAcross = kAcross / kInBlock, kBlocksDown = kDown / kInBlock;
inline constexpr int kFar = 1000;

inline constexpr double kCamber = 0.10;  // how much higher the middle of a road lies than its gutters
inline constexpr double kCrown = 6;      // metres from the kerb, until it is that high

struct Along {
    double u, v;
};
inline Along along(Point p) { return {dot(p, kAlongFlinders), dot(p, kAlongSwanston)}; }

// How much higher the road is so far inside its kerb.
inline double camber(double inside) {
    const double t = std::clamp(inside / kCrown, 0.0, 1.0);
    return kCamber * t * (2 - t);
}

}  // namespace street

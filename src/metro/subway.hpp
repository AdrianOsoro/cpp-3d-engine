// The underground railway of a modern city: one line under each boulevard, from one edge of the city to the other.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "core/world.hpp"
#include "country/atlas.hpp"

namespace metro {

// Where trains run, as plain numbers, so they can be driven without looking at blocks. In world coordinates.
struct SubwayLine {
    Dir heading;                // along the line, away from its start
    double x, z;                // the middle between its two tracks, at the city's edge
    int track;                  // height of the ballast's top block
    int from, to;               // blocks from that edge where its tunnel begins and ends
    std::array<int, 4> stops;   // the middles of its stations
    // The right-hand track (kSubwayTrack to the right of the middle) is free from end to end. On the left one a train
    // built of blocks stands at this stop, and nowhere else.
    int train_stop;
};
inline constexpr int kSubwayTrack = 3;     // each track's middle, to the side of the line's
inline constexpr int kSubwayPlatform = 28; // half the length of a platform
std::array<SubwayLine, 2> subway_lines(const CitySite& site);

// A way down from the street. Whoever stands here can walk to every platform.
struct SubwayDoor {
    int line, stop;
    int x, y, z;  // the first free block at the top of the stairs
};

// Runs last, when the streets and buildings stand, because the stairs look for free ground beside the pavement.
std::vector<SubwayDoor> build_subway(World& world, const CitySite& site, std::uint64_t seed);

}  // namespace metro

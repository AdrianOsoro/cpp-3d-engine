// Finds what lines there are in a region of the world.
#pragma once

#include <utility>
#include <vector>

#include "country/atlas.hpp"
#include "life/guided.hpp"
#include "life/lines.hpp"

namespace transit {

struct Found {
    GuidedLine line;
    std::vector<LevelCrossing> crossings;
    std::pair<long, long> place;  // a line that crosses several regions is found in each; this tells that it is the same
};
std::vector<Found> lines_in(const Atlas& atlas, const Fleet& fleet, int region_x, int region_z, std::uint64_t seed);

}  // namespace transit

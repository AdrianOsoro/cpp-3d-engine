// The wonders of the world: large, rare places that can be seen from far away and are worth a journey. The world is cut
// into blocks of three by three regions, the capital's in the middle of its own, and each block has at most one.
#pragma once

#include <optional>
#include <vector>

#include "country/sites.hpp"

struct Wonder {
    SiteKind kind;
    int region_x, region_z;
    double x, z;         // its middle
    double way_x, way_z;  // where its drive leaves the nearest road, for signs and taxis
    double distance;     // from the place that was asked about
};

bool is_wonder(SiteKind kind);
// The wonder that stands in this region, with its land.
std::optional<Site> wonder_of_region(const Atlas& atlas, int region_x, int region_z);
// Those nearest to a place, nearest first. It looks at the 25 blocks around, so it always finds some.
std::vector<Wonder> nearest_wonders(const Atlas& atlas, double x, double z, std::size_t most = 3);

// Whether a region is Melbourne's or touches it. Its suburbs belong there, so nothing invented is built in them.
bool beside_melbourne(int region_x, int region_z);

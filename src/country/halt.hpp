// The little station where a village's road crosses the railway: a platform beside each track, shelters and lamps.
#pragma once

#include <optional>

#include "country/groundwork.hpp"

struct Halt {
    std::shared_ptr<const Highway> rails;
    double crossing;      // where the road crosses, in blocks travelled along the rails
    int way;              // the platforms lie before (-1) or after (1) it
    double begin, end;    // of the platforms, in blocks travelled, begin < end
};
inline constexpr double kHaltEdge = 7, kHaltBack = 12;  // sideways from the middle of the railway

// At most one in a region, and only where the rails lie on open ground.
std::optional<Halt> halt_in(const Atlas& atlas, int region_x, int region_z);
void plan_halt(Groundwork& works);

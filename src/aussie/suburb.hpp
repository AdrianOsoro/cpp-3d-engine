// A piece of suburb: two streets joined at both ends, houses back to back between them, a small park beside them, and
// drives to the public road at two places wherever the land has room for a second one.
#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "city/plan.hpp"
#include "core/world.hpp"
#include "country/atlas.hpp"
#include "country/sites.hpp"

namespace aussie {

// A straight road from the ring of streets, at a, to the public road, at b.
struct Drive {
    double ax, az, bx, bz;
    double from, to;  // heights of the ground
    std::shared_ptr<const Highway> road;
    double length() const;
    double level(double along) const;
};
inline constexpr double kDriveHalf = 4;

std::vector<Drive> drives_of(const Atlas& atlas, const Site& site);

// Shapes the land for the drives and claims it. `near_road` is for columns whose ground belongs to a road.
void shape_drives(const World& world, const Atlas& atlas, const Site& site, Map<float>& height, Map<unsigned char>& used, const std::function<bool(int, int)>& near_road);

void build_suburb(World& world, const Atlas& atlas, const Site& site);

// Is this a place for a suburb rather than for something else of that size?
bool wants_suburb(const Site& site);

}  // namespace aussie

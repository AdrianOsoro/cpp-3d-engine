// Where the big shopping centre lies: in the region between Melbourne and the capital, beside the freeway that joins them.
#pragma once

#include <optional>

class Atlas;
struct Site;

namespace shops {

// Melbourne's region is -2, 0 for every seed; the centre is in the next one to the east.
inline constexpr int kCentreX = -1, kCentreZ = 0;
constexpr bool is_centre_region(int region_x, int region_z) { return region_x == kCentreX && region_z == kCentreZ; }

inline constexpr int kCentreLong = 300, kCentreDeep = 130;

// The land there is a gentle plain, as it is round Melbourne, so that there is room for the centre with every seed.
// `level` is the land's height at the capital's end; `freedom` is how much small relief is added afterwards.
void soften(double x, double z, double level, double& height, double& freedom);

// Clear of the village and of all roads, close to a paved one. The same for the same atlas.
std::optional<Site> centre_site(const Atlas& atlas);

}  // namespace shops

// Where the big shopping centre lies: in the region east of Melbourne, beside the freeway.
#pragma once

#include <optional>

#if __has_include("aussie/area.hpp")
#include "aussie/area.hpp"
#endif

class Atlas;
struct Site;

namespace shops {

// The centre is in the region east of Melbourne's, on the freeway out of the city. Until the branch that says where
// Melbourne is has been merged, its place is written down here.
#if __has_include("aussie/area.hpp")
inline constexpr int kCentreX = aussie::kMelbourneX + 1, kCentreZ = aussie::kMelbourneZ;
#else
inline constexpr int kCentreX = -16 + 1, kCentreZ = 0;
#endif
constexpr bool is_centre_region(int region_x, int region_z) { return region_x == kCentreX && region_z == kCentreZ; }

inline constexpr int kCentreLong = 300, kCentreDeep = 130;

// The land there is a gentle plain, as it is round Melbourne, so that there is room for the centre with every seed.
// `level` is the height of that plain; `freedom` is how much small relief is added afterwards.
void soften(double x, double z, double level, double& height, double& freedom);

// Clear of the village and of all roads, close to a paved one. The same for the same atlas.
std::optional<Site> centre_site(const Atlas& atlas);

}  // namespace shops

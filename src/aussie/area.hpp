// Where the world is Australian. Everything that is built or grown asks share(): 1 for several regions round Melbourne,
// falling smoothly to 0 beyond. A function of the place alone, so regions on both sides of a border agree.
#pragma once

#include <cmath>

#include "core/biomes.hpp"
#include "core/noise.hpp"
#include "core/world.hpp"

namespace aussie {

// The region that Melbourne fills, on the grid of cities (both numbers even). Everything Australian follows from it.
inline constexpr int kMelbourneX = -2, kMelbourneZ = 0;

inline constexpr double kWholly = 3.3 * region_size;    // up to here all is Australian
inline constexpr double kNotAtAll = 4.4 * region_size;  // and from here nothing is

inline constexpr double middle_x() { return (kMelbourneX + 0.5) * region_size; }
inline constexpr double middle_z() { return (kMelbourneZ + 0.5) * region_size; }

// Blocks from the middle of Melbourne.
inline double from_melbourne(double x, double z) { return std::hypot(x - middle_x(), z - middle_z()); }

// How Australian a place is, 0 to 1. The capital, an old European town, and the land right round it never are.
inline double share(double x, double z) {
    constexpr double kCapital = 256, kCapitalRoom = 330, kCapitalFade = 470;  // its walls, then the land it sees
    const double wobble = 0.35 * region_size * (fbm2(0xa055, x / 420, z / 420, 2) - 0.5);
    const double old_town = smoothstep(kCapitalRoom, kCapitalFade, std::hypot(x - kCapital, z - kCapital));
    return smoothstep(kNotAtAll, kWholly, from_melbourne(x, z) + wobble) * old_town;
}

// Yes or no for one column; where the lands meet they mix in patches rather than along a line.
inline bool here(double x, double z) {
    const double s = share(x, z);
    return s >= 1 || (s > 0 && s > 0.15 + 0.7 * noise2(0xa056, x / 23, z / 23));
}

// The country gets drier towards the north, where the mallee and its red soil begin. 0 green, 1 red and dry.
inline double dryness(double x, double z) {
    const double inland = (middle_z() - z) / region_size;  // regions north of the city
    return smoothstep(0.7, 3.2, inland + 1.3 * (fbm2(0xa057, x / 700, z / 700, 2) - 0.5));
}

// The warmth to use instead of the world's own (see Atlas::warmth): no snow and no desert here.
inline double warmth(double x, double z) { return 0.485 + 0.09 * dryness(x, z); }

// The colour of the land where nothing is built: bush in patches between straw-coloured paddocks.
inline double woods(double x, double z) { return fbm2(0xa058, x / 210, z / 210, 3); }
inline biome::Kind colouring(double x, double z) {
    if (dryness(x, z) + 0.25 * (noise2(0xa059, x / 37, z / 37) - 0.5) > 0.55) {
        return biome::Kind::mallee;
    }
    return woods(x, z) > 0.47 ? biome::Kind::bush : biome::Kind::paddock;
}

}  // namespace aussie

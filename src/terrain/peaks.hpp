// What makes high land look like mountains: ridges, gullies, cliffs with ledges, and now and then a volcano.
#pragma once

#include <cstdint>
#include <optional>

namespace nature {

struct Volcano {
    static constexpr double kFoot = 178;     // radius where its slopes end
    static constexpr double kRim = 31;       // radius of the crater's edge
    static constexpr double kPool = 12;      // of the lava in it
    double x, z;
    int lava;  // height of the lava's surface
};

// The volcano whose slopes reach this place.
std::optional<Volcano> volcano_near(std::uint64_t seed, double x, double z);
// Shapes land of height `h`; `highland` says from 0 to 1 how mountainous this part of the world is.
double shape_peaks(std::uint64_t seed, double x, double z, double h, double highland);

}  // namespace nature

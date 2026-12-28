// The rides of a theme park. Each stands within its own part of the plot.
#pragma once

#include "country/leisure_kit.hpp"

namespace leisure {

struct Colours {
    std::string_view first, second, third;  // dye names
    std::string of(std::string_view colour, std::string_view kind) const { return std::string(colour).append("_").append(kind); }
};

// Each returns the place on the ground from which people reach the ride.
P2 roller_coaster(Plot& plot, const Rect2& area, const Colours& colours, Rng& rng);  // at least 64 x 50
P2 log_flume(Plot& plot, const Rect2& area, Rng& rng);                               // at least 36 x 48
P2 ferris_wheel(Plot& plot, int u, int v, int radius, const Colours& colours);       // in a plane along u; 9 deep
P2 carousel(Plot& plot, int u, int v, const Colours& colours);                       // 17 x 17
P2 drop_tower(Plot& plot, int u, int v, int height, const Colours& colours);         // 13 x 13
P2 swinging_ship(Plot& plot, int u, int v, double swing, const Colours& colours);    // 29 x 13
P2 haunted_house(Plot& plot, const Rect2& area, Rng& rng);                           // 26 x 22
P2 maze(Plot& plot, const Rect2& area, Rng& rng);                                    // sides of 3n + 1

}  // namespace leisure

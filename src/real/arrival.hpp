#pragma once

#include <optional>

#include "country/arrival.hpp"
#include "real/tile.hpp"

namespace real {

// The north-east corner of Flinders Street and Swanston Street, across the crossing from the station's main entrance.
inline constexpr int kArrivalX = 22, kArrivalZ = -32;

// The nearest place to that where one can stand in the open, on the ground and beside the carriageways, looking at the
// station. Empty in every other region, so that players keep logging in there whatever was built last.
std::optional<Arrival> arrival_in(const World& world, const Tile& tile);

}  // namespace real

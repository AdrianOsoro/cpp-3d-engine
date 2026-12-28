#pragma once

#include <optional>

#include "country/arrival.hpp"

namespace real {

// The footpath before the main entrance of Flinders Street Station, which faces the crossing at 0, 0 from the south-west.
inline constexpr int kArrivalX = -14, kArrivalZ = 14;

// The nearest place to that where one can stand in the open. Empty in every other region, so that players keep logging in
// there whatever was built last.
std::optional<Arrival> arrival_in(const World& world);

}  // namespace real

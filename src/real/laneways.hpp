// The city's laneways as people know them: bluestone setts with a drain in the middle, walls covered with paint, cafe
// tables under awnings, bins, lamps and fire stairs. The paintings are made up; none copies a real one.
#pragma once

#include "real/ground.hpp"

namespace real::laneways {

// Call it when buildings and street furniture stand and before blocks are joined up.
void dress_laneways(World& world, const Ground& ground);

}  // namespace real::laneways

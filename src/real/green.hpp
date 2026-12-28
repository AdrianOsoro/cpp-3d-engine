// Parks, sports grounds, car parks and trees.
#pragma once

#include "real/bush/bush.hpp"
#include "real/ground.hpp"

namespace real {

// The surface of everything that is not a way: grass, sand, courts with their lines, bays for parked cars.
void lay_areas(World& world, const Ground& ground);
// The map's own trees by species and height, woods where it draws woods, and trees along streets where it knows none.
// The open country's own woods come from bush/.
void plant_trees(World& world, const Ground& ground, const bush::Bush& bush);

}  // namespace real

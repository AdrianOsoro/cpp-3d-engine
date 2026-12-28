// What stands in lines across the country: fences, walls, hedges, cliffs, dams and power lines.
#pragma once

#include "core/world.hpp"
#include "real/ground.hpp"
#include "real/lines.hpp"

namespace real {

// Before trees and street furniture: fences, walls, hedges, cliffs and dams.
void build_lines(World& world, const Ground& ground, const TileLines& lines);
// After everything else, so that wires keep clear of it: towers, poles and their wires.
void string_power_lines(World& world, const Ground& ground, const TileLines& lines);

}  // namespace real

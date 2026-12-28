// Moving stairs, moving ramps and lifts. They stand still, but look and can be walked like the real thing.
#pragma once

#include <vector>

#include "metro/kit.hpp"

namespace shops {

using metro::Kit;

// One flight, two wide with a balustrade on both sides: four across. The first step is at (u, v), the flight climbs one
// block each step towards `up`, and the width grows towards the right or the back. h is the floor it starts from.
void escalator(const Kit& kit, int u, int h, int v, Side up, int rise);
// The same for trolleys: half as steep, three wide, five across.
void travelator(const Kit& kit, int u, int h, int v, Side up, int rise);
// A glass shaft of 4 by 4 with doors on every floor, in the form that src/play/lifts.cpp recognises: (u, v) is the wall
// block with the button, the doors are to its right as u grows, and one steps out towards `out`, the front or the back.
void lift(const Kit& kit, int u, int v, Side out, const std::vector<int>& floors, int top);

}  // namespace shops

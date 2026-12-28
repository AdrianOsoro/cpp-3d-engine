// Builds one region of the real Victoria from what the map says about it.
#pragma once

#include "real/lines.hpp"
#include "real/tile.hpp"

namespace real {

// The whole region, finished: land, water, streets, rails, buildings, trees, and all block states joined up. Give the world
// the heights that span_of(tile) asks for.
void build_real_region(World& world, const Tile& tile, const TileLines& lines = {});  // lines from load_lines(), if there are any

}  // namespace real

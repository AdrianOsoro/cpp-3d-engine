// Racecourses, circuits for motor racing and the enclosures of zoos.
#pragma once

#include <cstddef>
#include <filesystem>

#include "real/ground.hpp"
#include "real/lines.hpp"

namespace real {

// After the areas and streets, before the buildings and trees. What it lays counts as a lane afterwards, so nothing is planted there.
void lay_grounds(World& world, Ground& ground, const TileLines& lines);
// Reads them from the open map and saves them beside the tiles (kGrounds). Gives their number.
std::size_t write_grounds(const std::filesystem::path& map, const std::filesystem::path& tiles);

}  // namespace real

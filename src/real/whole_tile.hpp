// A tile with all its buildings: the map's own, and after them the houses that only aerial pictures show, where there is a
// file of them. Without such a file this is load_tile() and nothing else.
#pragma once

#include <filesystem>
#include <iterator>

#include "real/tile.hpp"
#if __has_include("real/houses.hpp")
#include "real/houses.hpp"
#endif

namespace real {

inline Tile load_whole_tile(const std::filesystem::path& tiles, int region_x, int region_z) {
    Tile tile = load_tile(tiles, region_x, region_z);
#if __has_include("real/houses.hpp")
    auto more = load_houses(tiles, region_x, region_z).houses;
    tile.buildings.insert(tile.buildings.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
#endif
    return tile;
}

}  // namespace real

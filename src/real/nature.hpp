// What grows in the areas of a tile, and the lookouts, picnic grounds, waterfalls and caves that have no name. They lie in a file
// of their own beside the tile, data/tiles/<region_x>_<region_z>.nature, and only where there is anything to say.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "real/tile.hpp"

namespace real {

struct AreaNote {
    std::int64_t area = 0;  // the id of an Area in the tile
    // forest: "pine" or "eucalypt", the rows of a plantation; farmland: its crop; wetland: "saltmarsh", "reedbed", "swamp",
    // "mangrove"... The map's own words, but for the forests.
    std::string detail;
};

struct TileNature {
    int region_x = 0, region_z = 0;
    std::vector<AreaNote> notes;  // in the order of the areas' numbers; an area of which the map says nothing has none
    // Kind place_name without a name; detail is viewpoint, picnic_site, camp_site, waterfall or cave_entrance. Those with a
    // name are among the tile's own spots. As there, each tile whose margin holds one has it.
    std::vector<Spot> spots;
};

// Empty when there is no file; throws and names the file when it is damaged or of another version.
TileNature load_nature(const std::filesystem::path& tiles, int region_x, int region_z);
// Leaves the file alone when nothing has changed, replaces it in one step, and takes it away when there is nothing to say.
void save_nature(const std::filesystem::path& tiles, const TileNature& nature);
std::filesystem::path nature_file(const std::filesystem::path& tiles, int region_x, int region_z);

}  // namespace real

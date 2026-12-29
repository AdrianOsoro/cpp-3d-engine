// Houses that the map does not have, from outlines that a program found on aerial pictures (Microsoft,
// GlobalMLBuildingFootprints, 2026-11-12, CDLA-Permissive-2.0; the licence lies beside the data).
// They lie in a file of their own beside a tile, data/tiles/<region_x>_<region_z>.houses, and only where there are any. The map's
// own buildings always win: none of these touches one.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "real/tile.hpp"

namespace real {

// Like a tile's own buildings: each house that reaches into the tile, margin included, whole and the same in every tile, in the
// order of its numbers. Their sort is that of the ground they stand on (school,
// hospital, industrial, commercial; a small one there is a shed), elsewhere "yes", as for a building of which the map says no more;
// the height is guessed from the
// size unless height_measured.
struct TileHouses {
    int region_x = 0, region_z = 0;
    std::vector<Building> houses;
};

// Empty when there is no file; throws and names the file when it is damaged or of another version.
TileHouses load_houses(const std::filesystem::path& tiles, int region_x, int region_z);
// Leaves the file alone when nothing has changed, replaces it in one step, and takes it away when there are no houses.
void save_houses(const std::filesystem::path& tiles, const TileHouses& houses);
std::filesystem::path houses_file(const std::filesystem::path& tiles, int region_x, int region_z);

// Their numbers start here, above all of the map's and the city's.
inline constexpr std::int64_t kFromPicture = 1LL << 55;

// ---- making them ----

struct Footprint {
    Line outline;
    float height = 0;  // metres; 0: unknown
    std::string sort = "yes";
};
// One line of a file: a GeoJSON feature with one ring. False if it is anything else or damaged. The text comes from outside and
// is not trusted.
bool read_footprint(std::string_view line, Footprint& out);
// The outline with straight walls and right angles; empty if there is no sensible one.
Line squared(const Line& outline);
// Why a house cannot stand in the tile's region; empty if it can.
std::string why_not(const Tile& tile, const Line& house);
// The sort of a house by the ground it stands on.
std::string sort_by_ground(const Tile& tile, const Line& house);
// Makes the files of these regions in `out`, mostly the folder of the tiles itself, from every *.geojsonl.gz in `footprints`.
// Gives back how many it added, and how many it left out and why.
std::map<std::string, long> add_houses(const std::filesystem::path& footprints, const std::filesystem::path& tiles, const std::filesystem::path& out, const std::vector<std::array<int, 2>>& regions, int threads);

}  // namespace real

// What stands in lines across the country: fences, walls, cliffs, dams and power lines. They lie in a second, small file beside
// a tile, data/tiles/<region_x>_<region_z>.lines, and only where there are any.
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "real/tile.hpp"

namespace real {

enum class LineKind : std::uint8_t {
    fence, wall, hedge,
    cliff, embankment,  // the low side is on the right of the points' direction
    dam_wall,
    power_line,         // high voltage, on towers
    street_power_line   // low voltage, on the poles along streets and farm tracks; the map calls it a minor line
};
struct MapLine {
    std::int64_t id = 0;  // the map's own; the same in every tile
    LineKind kind{};
    Line points;          // closed when the last is the first again
    // The bare land at each point, metres above the sea; the same in every tile. Wires and a dam's crest hang between points of
    // which one can lie where this tile knows no land.
    std::vector<float> ground;
    float height = 0;     // metres; 0: unknown
    std::string detail;   // "chain_link", "wood", "retaining_wall"; may be empty
    std::string name;     // of a dam
};

enum class PoleKind : std::uint8_t { tower, pole };
struct Pole {  // of a power line; it stands on a point of one
    std::int64_t id = 0;
    PoleKind kind{};
    Metres at{};
    float height = 0;     // metres; 0: unknown
};

struct Airfields;  // airfields.hpp

// As with ways, a line that passes through the tile, margin included, is there whole, and the same in every tile; a pole is in
// each tile whose margin holds it.
struct TileLines {
    int region_x = 0, region_z = 0;
    std::vector<MapLine> lines;
    std::vector<Pole> poles;
    std::shared_ptr<const Airfields> airfields;  // of the whole state, from a file of their own: save_lines leaves them out
    std::shared_ptr<const Airfields> grounds;    // racecourses, circuits and zoos (racing_and_zoos.hpp), in the same way
    bool empty() const { return lines.empty() && poles.empty(); }
};

// Empty when there is no file; throws and names the file when it is damaged or of another version.
TileLines load_lines(const std::filesystem::path& tiles, int region_x, int region_z);
// Leaves the file alone when nothing has changed, replaces it in one step, and takes it away when there are no lines.
void save_lines(const std::filesystem::path& tiles, const TileLines& lines);
// Where the lines of a region are, whether or not there are any: for whoever watches files for changes.
std::filesystem::path lines_file(const std::filesystem::path& tiles, int region_x, int region_z);

}  // namespace real

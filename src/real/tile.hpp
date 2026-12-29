// What the map says about one region of the real Victoria. The importer (src/real/import.cpp) writes these from open map
// data once; everything that builds reads them. All places are in blocks of the world, see geo.hpp.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <string>
#include <vector>

#include "core/world.hpp"
#include "real/geo.hpp"

namespace real {

// A tile also holds what lies this far outside its region, so that a road's bank, a roof or a tree that reaches over the
// border is built the same from both sides. Things are given whole, never cut at the border.
inline constexpr int kMargin = 64;
inline constexpr int kTileSide = region_size + 2 * kMargin;

using Line = std::vector<Metres>;
struct Outline {
    Line outer;               // closed: the last point is not repeated
    std::vector<Line> holes;  // courtyards, islands
};

enum class WayKind : std::uint8_t {
    motorway, trunk, primary, secondary, tertiary, residential, service, laneway, pedestrian, footway, cycleway, steps, track,
    tram, train, disused_rail, pier
};
struct Way {
    std::int64_t id = 0;        // the map's own; the same in every tile
    WayKind kind{};
    Line points;                // in the direction of travel where it is one-way
    std::string name;           // "Swanston Street"; may be empty
    std::string route;          // "M1", "C705"
    float width = 0;            // of the carriageway, in blocks; never 0 after importing
    std::uint8_t lanes = 1, lanes_back = 0;  // forwards and backwards along the points
    bool one_way = false, bridge = false, tunnel = false, roundabout = false, tram_inside = false, paved = true, footpath_left = true, footpath_right = true;
    std::int8_t layer = 0;      // above or below what it crosses
    std::uint8_t speed = 50;    // km/h
    // Ways that share a point here meet; the numbers are the map's own.
    std::vector<std::int64_t> nodes;  // one for each point
    // What the arrows on each lane allow, from the left as one drives; the map's words, "left;through|right". May be empty.
    std::string turn_lanes, turn_lanes_back;
    bool parking_left = false, parking_right = false;  // parked cars along the kerb; the width includes them
    // The bare land at each point, metres above the sea; the same in every tile. A bridge's deck runs between its two ends,
    // and an end can lie where this tile knows no land.
    std::vector<float> ground;
    // The height of the rails' bed at each point, metres above the sea, worked out along whole lines; empty for all other ways
    // and where that has not been done. load_tile takes it from the file beside the tile.
    std::vector<float> rail_height;
};

enum class RoofKind : std::uint8_t { unknown, flat, gabled, hipped, pyramidal, dome, skillion, round, spire };
struct Building {
    std::int64_t id = 0;
    Outline outline;
    float height = 0;           // from the ground to the top, metres; never 0 after importing
    float from = 0;             // where it starts: a bridge between towers, or a tower's upper part
    bool height_measured = false;  // false: guessed by the importer from storeys or sort
    std::uint16_t storeys = 0;  // 0: unknown
    RoofKind roof = RoofKind::unknown;
    std::string sort;           // the map's word: house, terrace, apartments, retail, church, train_station...
    std::string name, house_number, street;
    std::string material, colour, roof_colour;  // the map's words; mostly empty
    bool part = false;          // a piece of a larger building that has parts of different height
};

enum class AreaKind : std::uint8_t {
    sea, lake, river, swimming_pool, wetland, beach, park, garden, grass, forest, scrub, heath, farmland, orchard, vineyard,
    pitch, golf, playground, cemetery, parking, railway_land, industrial, commercial, residential, school, hospital, quarry, plaza, bare_rock, sand, snowfield
};
struct Area {
    std::int64_t id = 0;
    AreaKind kind{};
    Outline outline;
    std::string name, sport;    // sport of a pitch: "australian_football", "cricket", "tennis"
    // The surface of water, metres above the sea; the same in every tile. The sea, the docks and tidal rivers have 0, a lake
    // the lowest land along its outline. Not a number where there is no single level, as along a river.
    float level = std::numeric_limits<float>::quiet_NaN();
};

enum class SpotKind : std::uint8_t {
    tree, statue, fountain, memorial, artwork, signals, stop_sign, give_way_sign, hook_turn, crossing, tram_stop, bus_stop, station, station_entrance, shop, food, bench, bin, bollard,
    drinking_fountain, bicycle_stand, lamp, letterbox, fuel, bank, school, hospital, police, fire_station, library, place_of_worship,
    toilets, windmill, lighthouse, tower, peak, place_name
};
struct Spot {
    std::int64_t id = 0;
    SpotKind kind{};
    Metres at{};
    std::string name;           // a shop's name, a statue's title, a suburb's name
    std::string detail;         // a tree's species, a shop's trade, an artwork's sort
    float size = 0;             // a tree's height; 0: unknown
};

// A turn that is forbidden, or the only one allowed, from one way into another at a node.
struct TurnRule {
    std::int64_t from_way = 0, node = 0, to_way = 0;
    bool only = false;  // false: this turn is forbidden; true: every other one is
};

struct Tile {
    int region_x = 0, region_z = 0;
    // The bare land in metres above the sea, for each block column from x0 - kMargin; rows run along x. A height below 0 alone
    // does not mean sea: there is water only inside an Area of a water kind (sea, lake, river, swimming_pool), up to its level.
    // Below 0 and outside every such Area, or above its level, lies the dry floor of a quarry or open cut, down to -44; the Area
    // `quarry` goes round it. No deeper, because the world starts at -64, its lowest section, up to -49, is kept for the marks of
    // the version, and the ground needs a few blocks under its surface: a region with land at -48 or lower cannot be built. All
    // other dry land is at least 0.5.
    std::vector<float> land;
    std::vector<Way> ways;
    std::vector<Building> buildings;
    std::vector<Area> areas;    // the largest first, so that later ones lie on top
    std::vector<Spot> spots;
    std::vector<TurnRule> turn_rules;

    // World coordinates; anything outside the margin gives the nearest known height.
    float height(int x, int z) const;
};

// Tiles lie in data/tiles/<region_x>_<region_z>.bin. Loading one that does not exist throws and names the file.
Tile load_tile(const std::filesystem::path& tiles, int region_x, int region_z);
// The heights of the rails in one tile, in data/tiles/<region_x>_<region_z>.rails. They belong to exactly the tracks they were
// worked out for: load_tile says so and does without them when the tile has others, or when the file is damaged.
struct TileRails {
    struct Heights {
        std::int64_t way = 0;
        std::vector<float> heights;
    };
    int region_x = 0, region_z = 0;
    std::int64_t tracks = 0;  // from tracks_of()
    std::vector<Heights> ways;
};
// A number that changes with any point, node or ground height of the tile's railways.
std::int64_t tracks_of(const Tile& tile);
// Takes the file away when there are no ways.
void save_rails(const std::filesystem::path& tiles, const TileRails& rails);
std::filesystem::path rails_file(const std::filesystem::path& tiles, int region_x, int region_z);

// Leaves the file alone when nothing has changed; else it is replaced in one step.
void save_tile(const std::filesystem::path& tiles, const Tile& tile);
bool has_tile(const std::filesystem::path& tiles, int region_x, int region_z);
// Written in this version of the format and not before `since`.
bool is_current(const std::filesystem::path& tiles, int region_x, int region_z, std::filesystem::file_time_type since);

// The height of the sea in the world: metres above the sea plus this is a block's y. At 0 the game shows a place's true
// height, Mount Bogong (1,986 m) fits below Minecraft's highest possible 2,031, and the City Loop fits above -64.
inline constexpr int kSea = 0;

}  // namespace real

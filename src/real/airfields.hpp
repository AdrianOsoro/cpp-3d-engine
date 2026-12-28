// The runways, taxiways and aircraft stands of Victoria's airports and airstrips, with their markings and parked aircraft.
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "real/ground.hpp"
#include "real/lines.hpp"

namespace real {

enum class StripKind : std::uint8_t { runway, taxiway, stand, helipad };
struct AirStrip {
    StripKind kind{};
    std::string ref;   // "16/34", "A", "D12"
    int width = 0;     // blocks; 0: the map does not say
    bool grass = false;
    Line points;       // a stand's may be a single point
};
struct Stands;
// Those of the whole state in one list, since an aircraft's direction depends on taxiways far beyond a tile's margin.
struct Airfields {
    std::vector<AirStrip> strips;
    std::shared_ptr<const Stands> stands;  // what stands where, worked out once for all regions
};
std::shared_ptr<const Airfields> airfields_of(std::vector<AirStrip> strips);

// They lie in one file beside the tiles, TILES/airfields.txt. Loading keeps the list until the file changes and may be called
// from several threads; it gives nothing when there is no file, and throws and names the file when it is damaged.
std::filesystem::path airfields_file(const std::filesystem::path& tiles);
std::shared_ptr<const Airfields> load_airfields(const std::filesystem::path& tiles);
// The same for whoever has to go on without it: a file that cannot be read is reported once and counts as none.
std::shared_ptr<const Airfields> airfields_beside(const std::filesystem::path& tiles);
// A checksum of the strips and stands that reach a region, whatever else is in the list; 0: none do.
std::uint32_t airfields_mark(const Airfields& airfields, int region_x, int region_z);
// Replaces the file in one step; false: it already held the same and was left alone.
bool save_airfields(const std::filesystem::path& tiles, const std::vector<AirStrip>& strips);
// Reads them from the open map (airfields_import.cpp) and saves them. Gives their number.
std::size_t write_airfields(const std::filesystem::path& map, const std::filesystem::path& tiles);

// Until the file has come with the next exchange of the tiles; airfields_data.cpp goes then.
const std::vector<AirStrip>& airfield_strips();

// What is painted at the end of a runway that `from` looks along: "16L". The map is turned, and the numbers count from
// magnetic north.
std::string runway_number(const std::string& ref, Metres from, Metres to);

// After the areas and streets, before the buildings. The cover of what it paves becomes a lane, so that no tree, fence or bench
// comes to stand there.
void lay_airfields(World& world, Ground& ground, const TileLines& lines);
// Aircraft on their stands, after the buildings.
void park_aircraft(World& world, const Ground& ground, const TileLines& lines);

}  // namespace real

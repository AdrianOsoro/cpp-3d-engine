// The runways, taxiways and aircraft stands of Victoria's airports and airstrips, with their markings and parked aircraft.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "real/ground.hpp"

namespace real {

enum class StripKind : std::uint8_t { runway, taxiway, stand, helipad };
struct AirStrip {
    StripKind kind{};
    std::string ref;   // "16/34", "A", "D12"
    int width = 0;     // blocks; 0: the map does not say
    bool grass = false;
    Line points;       // a stand's may be a single point
};
const std::vector<AirStrip>& airfield_strips();  // airfields_data.cpp, made by list_airfields

// What is painted at the end of a runway that `from` looks along: "16L". The map is turned, and the numbers count from
// magnetic north.
std::string runway_number(const std::string& ref, Metres from, Metres to);

// After the areas and streets, before the buildings.
void lay_airfields(World& world, const Ground& ground);
// Aircraft on their stands, after the buildings.
void park_aircraft(World& world, const Ground& ground);

}  // namespace real

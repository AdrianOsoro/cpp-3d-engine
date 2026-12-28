// Where and when each kind of vehicle is seen, as one table. Traffic, car parks and ships draw from it.
#pragma once

#include <string_view>
#include <vector>

#include "life/vehicles.hpp"

enum class Area : std::uint8_t { centre, suburb, freeway, country, farm, port, building_site, old_town, water };
inline constexpr std::size_t kAreas = 9;

// The area a piece of road belongs to; `from_centre` is the distance in blocks to the middle of its city.
Area area_of(Way way, double from_centre);

// How common a kind is there at that hour (0 to 24): only the ratio between kinds counts. 0 if it is never seen.
double share(std::string_view kind, Area area, double hour);
// Averaged over the places where it is seen, by day.
double usual_share(std::string_view kind);

// The names in the table.
std::vector<std::string_view> kinds_in_the_table();

// Indices into fleet.kinds for the bays of a car park, the common kinds more often.
std::vector<int> parked_kinds(const Fleet& fleet);

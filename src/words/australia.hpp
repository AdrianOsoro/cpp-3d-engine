// The real names of Melbourne and Victoria, for the part of the world that is modelled on them. Towns keep roughly their
// true direction from Melbourne; distances are the world's own, much shorter ones.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "core/extras.hpp"

namespace names::australia {

// The region that Melbourne fills; the same as aussie::kMelbourneX and kMelbourneZ.
inline constexpr int kMelbourneX = -2, kMelbourneZ = 0;
constexpr bool is_melbourne(int region_x, int region_z) { return region_x == kMelbourneX && region_z == kMelbourneZ; }

// The town, city or suburb of a region; empty outside Victoria and in the region of the old capital.
std::string_view town(int region_x, int region_z);
inline bool is_here(int region_x, int region_z) { return !town(region_x, region_z).empty(); }

// Street names as on the signs of Victorian towns, without repeats among the first 14 of a region.
std::string street(int region_x, int region_z, int number, bool runs_east);
// The number on the green signs, such as "M1"; empty where there is no such freeway.
std::string_view freeway(int region_x, int region_z, bool runs_east);
std::string_view freeway_name(int region_x, int region_z, bool runs_east);  // "Monash Fwy"

// Stations of the City Loop and of the suburban lines, in the order of travel out of the city.
struct RailLine {
    std::string_view name;
    std::span<const std::string_view> stations;
};
std::span<const std::string_view> city_loop();
std::span<const RailLine> suburban_lines();

// For visitors: what there is to see in Melbourne.
Book guide();

}  // namespace names::australia

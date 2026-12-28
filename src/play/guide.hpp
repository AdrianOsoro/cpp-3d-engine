// Real places near a player: what they are called, how far and in which direction, and which are sights.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "life/network.hpp"
#include "life/traffic.hpp"

namespace play {

enum class PlaceKind : std::uint8_t { capital, city, village, site, landmark };

struct KnownPlace {
    PlaceKind kind;
    std::string name;  // "Larchford", "the airport of Larchford"
    std::string sort;  // "city", "village", "airport", "beach" ...; what a taxi menu shows
    Spot at;           // roughly where people arrive; y is only a guess
    double reach;      // this near, one has seen it
};

// Every place in the regions within `regions` of a point, nearest first. Always the same for the same world.
std::vector<KnownPlace> places_near(const Network& network, double x, double z, int regions);
std::string city_name(std::uint64_t seed, int region_x, int region_z);
std::string village_name(std::uint64_t seed, int region_x, int region_z);

std::string_view direction(double dx, double dz);          // "north-east"
std::string way_to(const Spot& from, const Spot& to);      // "about 250 blocks north-east"
// Which way to turn for someone who looks this way: an arrow for a line of text.
std::string_view arrow(const Spot& from, float yaw, const Spot& to);

}  // namespace play

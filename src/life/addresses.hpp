// Where the stations, hospitals, schools and parks of a city are, by the plan of blocks in src/metro.
#pragma once

#include <map>
#include <optional>
#include <vector>

#include "life/network.hpp"

namespace services {

enum class Place : std::uint8_t { fire_station, police_station, hospital, school, park };

struct Address {
    Place place;
    Spot at;           // the middle of the plot
    double reach = 0;  // half of its size
};

class Addresses {
public:
    // The nearest one in the same city.
    std::optional<Address> nearest(const Network& network, Place place, const Spot& to);

private:
    const std::vector<Address>& in_region(const Network& network, RegionKey region);
    std::map<RegionKey, std::vector<Address>> known_;
};

}  // namespace services

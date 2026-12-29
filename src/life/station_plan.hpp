// The floors that people can stand on in and around the stations of one region, taken from its finished blocks: street, hall,
// stairs and platforms alike. Which way leads from the street to a train is found on them later, across regions.
#pragma once

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "core/world.hpp"
#include "life/orders.hpp"

namespace real {
struct Tile;
}

struct StationPlan {
    static constexpr int kLevels = 4;
    static constexpr std::int16_t kNone = std::numeric_limits<std::int16_t>::min();
    // Half blocks of the world, twice over, and one more on a stair: from stair to stair one can climb a whole block.
    static constexpr std::int16_t floor(int halves, bool stair) { return static_cast<std::int16_t>(2 * halves + (stair ? 1 : 0)); }
    static constexpr bool is_stair(std::int16_t f) { return (f & 1) != 0; }
    static constexpr int height(std::int16_t f) { return (f - (f & 1)) / 2; }
    struct Floors {
        std::string station;
        Spot at;
        int x0 = 0, z0 = 0, width = 0, depth = 0;
        std::vector<std::int16_t> feet;  // kLevels for each column, row by row, from below; see floor()
    };
    std::vector<Floors> stations;
};
StationPlan plan_stations(const real::Tile& tile, const World& built);

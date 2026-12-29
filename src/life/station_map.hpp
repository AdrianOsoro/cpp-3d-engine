// The floors of one station as a map on which ways are found: from the street through the gates, up and down stairs and
// along the platforms. It is put together from all regions in which the station lies.
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "life/network.hpp"
#include "life/station_plan.hpp"

class StationMap {
public:
    explicit StationMap(const std::vector<StationPlan::Floors>& parts);

    // The cell in which somebody stands at this place, or the nearest within `reach` blocks; -1 if there is none.
    int cell_at(const Spot& at, double reach) const;
    Spot place(int cell) const;

    // For every cell that can be reached from one, the next cell on the shortest way there; -1 for the others.
    std::vector<int> ways_to(int goal) const;
    // The way from a cell to the goal of `ways`; nothing if it cannot be reached. Straight where nothing is in the way.
    std::optional<Path> path(const std::vector<int>& ways, int from) const;

private:
    struct Column {
        int x, z;
    };
    Column column(int cell) const { return {cell / StationPlan::kLevels % width_ + x0_, cell / StationPlan::kLevels / width_ + z0_}; }
    int step(int cell, int dx, int dz) const;  // the cell beside it that one can walk to, or -1
    bool straight(int from, int to) const;

    int x0_ = 0, z0_ = 0, width_ = 0, depth_ = 0;
    std::vector<std::int16_t> feet_;
};

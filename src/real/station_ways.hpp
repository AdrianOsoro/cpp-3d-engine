// How people get through Flinders Street Station: the gates in its hall, the way down from there to each platform, and the
// platforms' edges. Everything follows from the tile alone, so whoever loads the tile knows it without the finished world.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "real/tile.hpp"

namespace real {

// The hall's floor and the walk behind the gates lie in this block, whatever runs below; its underside is at this height.
inline constexpr int kHallFloor = 7;
inline constexpr double kHallUnderside = kHallFloor;
// So much must stay free above the rails below them: a train is 4.0 high.
inline constexpr double kUnderHall = 4.5;

struct StationWays {
    struct Gate {
        Metres at;        // the middle of the way through
        Metres to;        // the way to the platforms, of length 1
        double feet = 0;  // the height people stand on
        double width = 0;
    };
    // From the walk behind the gates to a platform, in steps of half a block.
    struct Stairs {
        Metres head, foot;
        double head_feet = 0, foot_feet = 0, width = 0;
        int platform = 0;  // counted along the gates from Flinders Street to the river
    };
    // Where people wait for trains on one track, right beside it.
    struct Edge {
        std::int64_t track = 0;  // the way's number
        int side = 1;            // of the track as its points run: 1 and -1 as StreetPlan::place takes them
        Line points;
        std::vector<double> feet;  // for each point
    };
    std::vector<Gate> gates;
    std::vector<Stairs> stairs;
    std::vector<Edge> edges;
};
// Empty where the tile holds no part of the station, or no heights of its rails (Way::rail_height).
StationWays flinders_ways(const Tile& tile);
// The hall or its walk lies over this column, with kHallUnderside as its lowest point. Takes the station's outline, not the
// heights of rails.
bool below_flinders_hall(const Tile& tile, int x, int z);

namespace built {

// The height of the platforms' floor, column by column.
class PlatformFloors {
public:
    explicit PlatformFloors(const Tile& tile);
    ~PlatformFloors();
    PlatformFloors(const PlatformFloors&) = delete;
    PlatformFloors& operator=(const PlatformFloors&) = delete;

    static constexpr int kLeave = -100000;  // no platform, or it stays as it was built
    bool any() const { return plan_ != nullptr; }
    // In half blocks of the world, what people stand on.
    int feet(int x, int z) const;
    // A track runs below the hall or its walk here: nothing from kHallFloor up is in a train's way.
    bool under_hall(int x, int z) const;
    // The rails that pass below the hall or its walk here, in half blocks; kLeave where there are none.
    int rail_below(int x, int z) const;
    // The walk behind the gates ends here above a track or lower land: a railing stands on it.
    bool railing(int x, int z) const;
    StationWays ways() const;

private:
    struct Plan;
    std::unique_ptr<Plan> plan_;
};

}  // namespace built
}  // namespace real

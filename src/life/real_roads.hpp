// The lanes, junctions and turns of one region of the real map, ready to be joined to those of its neighbours. A region is
// planned from its own tile alone. Lanes are cut where they pass into the next region, and the two regions agree on where.
#pragma once

#include <compare>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

#include "life/network.hpp"
#include "life/rail_net.hpp"
#include "life/real_walks.hpp"
#include "life/street_places.hpp"

namespace real {
struct Tile;
}

struct RoadPlan {
    // A lane at the place where one region hands it to the next.
    struct Seam {
        std::int64_t way = 0;
        int cut = 0, lane = 0;
        auto operator<=>(const Seam&) const = default;
    };
    struct Piece {
        Lane lane;
        double speed = 7;
        std::optional<Seam> from, to;  // else it starts or ends at a junction of this region
    };
    struct Turn {
        int from = 0, to = 0;  // pieces
        Path path;
        int north_south = -1, rank = 0;
        bool direct = false;  // no street inside the junction to follow
        std::vector<std::pair<double, double>> walked{};  // see Lane::walked
    };
    struct Meeting {
        Spot at;
        bool signals = false;
        bool flows = false;    // one road that goes on: nobody has to wait
        std::vector<Turn> turns;
    };
    std::vector<Piece> pieces;
    std::vector<Meeting> meetings;
    std::vector<RoadMouth> mouths;
    WalkPlan walks;            // only with RealRoads::plan
    WorkPlan work;             // only with RealRoads::plan
    std::vector<Spot> blocked; // where something stands in the way of a lane or turn
    int left_out = 0;          // lanes and turns with something in the way, and lanes that lead nowhere else
};

// With the finished blocks of the region, lanes and turns that something blocks are left out.
RoadPlan plan_roads(const real::Tile& tile, const World* built);

// The top of the block nearest to this height, no farther off than `reach`, that has room
// above it for a vehicle, or for somebody who is only `tall` blocks high.
std::optional<double> surface_near(const World& built, double x, double y, double z, double reach, int tall = 3);

// The first place along a path without room for a vehicle that reaches so far to either side, if any. Only looks at blocks of the given region.
std::optional<Spot> first_block(const World& built, const Path& path, double from, double to, double half);

// The folder with the map's tiles.
class RealRoads {
public:
    explicit RealRoads(std::filesystem::path tiles) : tiles_(std::move(tiles)) {}
    virtual ~RealRoads() = default;
    bool has(RegionKey region) const;
    // Takes some seconds, for it builds the region to see what stands in the way. Can be called from any thread.
    virtual RoadPlan plan(RegionKey region) const;
    // The railway tracks need only the tile: well under a second.
    RailPlan rails(RegionKey region) const;
    // The game never waits for a plan: it is made beside it. Tests want every run to be the same, so there it is made at once, in
    // the step in which it is due.
    virtual bool at_once() const { return false; }
    virtual bool is_due(RegionKey) const { return true; }

private:
    std::filesystem::path tiles_;
};

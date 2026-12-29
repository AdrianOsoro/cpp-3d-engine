// Where people walk on the real map: footpaths, laneways, paths and steps as they were built, the corners between them, the
// crossings, and the squares where they linger. Worked out for one region from its tile and its finished blocks.
#pragma once

#include <optional>
#include <vector>

#include "life/network.hpp"

namespace real {
struct Tile;
struct Ground;
class StreetPlan;
}

// Where a road opens into a junction, for those who want to cross it there.
struct RoadMouth {
    std::size_t way = 0;  // index in the tile
    float clear_at = 0, stop_at = -1;
    int outward = 1;
    bool walk = false;    // a crossing is painted there
    bool lights = false, drives_along_x = false;  // which of the two rounds of signals its traffic obeys
    Spot junction;
};

struct WalkPlan {
    struct Crossing {
        std::optional<Spot> signals;  // the junction with lights that it belongs to
        bool crosses_north_south = false;
    };
    struct Link {
        int piece = 0;
        double at = 0;
    };
    struct Piece {
        Path path;
        std::optional<Crossing> crossing;
        double density = 0;  // people for each block
        bool narrow = false; // no room to keep to one side
        std::vector<Link> from_start, from_end;
        std::vector<std::pair<double, double>> over_tracks{};  // where it runs over tracks of trams
    };
    struct Square {
        int x0 = 0, z0 = 0, width = 0, depth = 0, y = 0;
        std::vector<bool> inside;  // row by row
        double cells_each = 30;    // for one person
    };
    std::vector<Piece> pieces;
    std::vector<Square> squares;
};

WalkPlan plan_walks(const real::Tile& tile, const real::StreetPlan& streets, const real::Ground& ground, const World& built, const std::vector<RoadMouth>& mouths);

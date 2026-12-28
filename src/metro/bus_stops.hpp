// Where buses and coaches stop in a modern city, and the shelters there. Both the generator and the program that drives
// the buses use this, so it depends only on the city's place. Lines are lists of street pieces, whatever the street
// plan, so a city with other streets only has to list its pieces.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/world.hpp"
#include "country/atlas.hpp"

namespace metro {

// Part of a street between two crossings, in the direction a bus drives along it.
struct StreetPiece {
    double x0, z0, x1, z1;   // the street's middle line
    double lane;             // from there to the middle of the lane that buses use, on the side they drive on
    double kerb;             // and to the first row beside the lane where people can stand
};

struct BusStop {
    std::string name;
    double x, y, z;          // the middle of the strip where people get on; y is where feet are
    double along_x, along_z; // the direction of traffic, a unit vector
    double away_x, away_z;   // from the road into the pavement
    double lane;             // from the strip back to the middle of the lane
    bool coach;              // for coaches to other cities
    std::string colour;      // of its sign
};

struct BusLine {
    int number;
    std::string colour;      // red, green, blue or orange
    std::vector<int> stops;  // in order; after the last comes the first
};

struct BusPlan {
    std::vector<BusStop> stops;
    std::vector<BusLine> lines;
};

// Puts stops along the pieces of a loop, about this far apart, and adds the loop as a line.
void add_bus_line(BusPlan& plan, int number, const std::string& colour, const std::vector<StreetPiece>& loop, double y, double apart);
void add_coach_stop(BusPlan& plan, const StreetPiece& piece, double y);

BusPlan bus_plan(const CitySite& site);

// Nothing else may stand here: a block column in world coordinates.
bool at_bus_stop(const BusPlan& plan, int x, int z);
// `ground` is the height of the pavement. Run before blocks are connected.
void build_bus_stops(World& world, const BusPlan& plan, int ground);

}  // namespace metro

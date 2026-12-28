// Airports, airfields and seaports, and where things that move may use them. Everything here depends only on the site
// (and for seaports on the land), so whatever drives aircraft and ships can ask at any time, without the blocks.
// Coordinates are world coordinates of block middles; `y` is the block one stands on.
#pragma once

#include <optional>
#include <vector>

#include "country/aircraft.hpp"
#include "country/atlas.hpp"
#include "country/sites.hpp"

struct RunwayLine {
    double x0, z0, x1, z1;  // the two ends of the middle line
    int y;
    int half_width;
    bool paved;
};
// Airports and airfields have one runway.
std::optional<RunwayLine> runway_of(const Site& site);

struct AircraftStand {
    double x, z;  // where the nose is
    int y;
    Dir nose;     // where the nose points
    Aircraft largest;
    bool taken;   // an aircraft made of blocks stands there; the others are free for moving ones
};
std::vector<AircraftStand> stands_of(const Site& site);
// The taxiway's middle line, beside the runway; nothing on an airfield. Aircraft that are wider than `regional_jet`
// should taxi on the runway instead, because the tails of parked ones reach close to the taxiway.
std::optional<RunwayLine> taxiway_of(const Site& site);

struct ShipBerth {
    double x0, z0, x1, z1;  // the middle line of the water beside the quay, from stern to bow
    int half_width;         // of the widest ship that fits
    bool taken;
};
std::vector<ShipBerth> berths_of(const Atlas& atlas, const Site& site);
// The way in from the open sea to the empty ferry berth: from just beyond that berth to the edge of the site.
std::optional<ShipBerth> fairway_of(const Atlas& atlas, const Site& site);

void build_airport(World& world, const Atlas& atlas, const Site& site);
void build_airfield(World& world, const Atlas& atlas, const Site& site);
void build_seaport(World& world, const Atlas& atlas, const Site& site);

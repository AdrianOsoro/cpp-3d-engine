// Yards: what stands on each kind of plot, and where. The buildings themselves are in farm_buildings.cpp and
// farm_trades.cpp.
#pragma once

#include <vector>

#include "country/farms.hpp"

enum class Piece : std::uint8_t {
    house, great_barn, cow_shed, dairy_hall, pig_sty, coop, stable, sheep_fold, machine_shed, silos, grain_bins, kitchen_garden, dung_heap, wood_store, courtyard_well,
    winery, press_barn, windmill, glasshouse, potting_shed, nursery_beds, fish_pond, smokehouse, shop, market_hall, beehives, haystack,
};

struct Placed {
    Piece piece;
    int width, depth;  // along its front, and from front to back
};

// Two columns face each other over a yard, and a row closes it at the back. The front is open to the track.
struct Yard {
    std::vector<Placed> left, right, back;
    int width = 0, depth = 0;
    int left_depth = 0, right_depth = 0, back_depth = 0;
};
Yard lay_out_yard(FarmKind kind, Climate climate, std::uint64_t seed);
void build_yard(World& world, const FarmPlot& plot, Farms& farms);

// Plants the fields and lays the lanes.
void plant_fields(World& world, const FarmLand& land, const FarmPlan& plan, Farms& farms);

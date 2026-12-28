// The skin of the countryside: rock, soil, sand and snow by climate, and the sea with its bed.
#pragma once

#include "city/plan.hpp"
#include "core/world.hpp"
#include "country/atlas.hpp"

namespace nature {
class Strata;
}

// How warm each column is; the smooth number, and the same roughened so that two climates mix where they meet.
struct Weather {
    Map<float> warmth;
    Map<float> rough;
};
// The roughened number at any place, for those who must also know what lies beyond the border.
double rough_warmth(const Atlas& atlas, int x, int z);
Weather weather_of(const Atlas& atlas, int x0, int z0);

// `used` marks columns that buildings, fields or resorts have claimed.
// `strata` is the rock of the inland cliffs.
void lay_ground(World& world, const Atlas& atlas, const Weather& weather, const Map<float>& height, const Map<unsigned char>& used, const nature::Strata& strata);
// Weed, reefs, rocks, wrecks and ice. Leaves used columns alone.
void furnish_sea(World& world, const Atlas& atlas, const Weather& weather, const Map<float>& height, const Map<unsigned char>& used);
// Shells, driftwood and dune grass on the beaches.
void furnish_shore(World& world, const Atlas& atlas, const Weather& weather, const Map<float>& height, const Map<unsigned char>& used);
// Run once everything stands: holds up loose sand over tunnels, dams the sea beside roads that dip below it, and takes
// away any cactus that touches something, since the live game would let all three collapse.
void make_it_last(World& world);
// Run after everything else has been built: a cover of snow in the cold.
void let_it_snow(World& world, const Atlas& atlas, const Weather& weather);

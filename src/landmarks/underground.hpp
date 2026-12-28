#pragma once

#include <cstdint>

#include "city/plan.hpp"

// Everything below the streets: the sewers under the main roads with ladders up into the alleys, a passage from them to the
// cathedral's crypt, the castle's dungeon, and the hidden stair from there down to the dwarven hall inside the mountain.
void build_underground(World& world, const CityPlan& plan, std::uint64_t seed);

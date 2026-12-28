#pragma once

#include <cstdint>

#include "city/plan.hpp"

// The city wall with its walk, battlements, towers and gatehouses, and an arch where the river passes under it.
void build_city_wall(World& world, const CityPlan& plan, std::uint64_t seed);
// Every place a road crosses the river.
void build_bridges(World& world, const CityPlan& plan);

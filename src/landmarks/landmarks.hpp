#pragma once

#include <cstdint>

#include "city/plan.hpp"

void build_cathedral(World& world, const CityPlan& plan);
void build_castle(World& world, const CityPlan& plan, std::uint64_t seed);
// Piers, cranes, three ships and the lighthouse.
void build_harbour(World& world, const CityPlan& plan, std::uint64_t seed);

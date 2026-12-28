#pragma once

#include <cstdint>

#include "city/plan.hpp"

// Fenced plots behind the houses: box hedges and flower beds for the rich, rows of vegetables for everyone else. The ground
// they take is marked in the plan, so no tree is planted there.
void plant_gardens(World& world, CityPlan& plan, std::uint64_t seed);

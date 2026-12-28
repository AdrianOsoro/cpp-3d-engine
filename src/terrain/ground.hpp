#pragma once

#include <cstdint>

#include "city/plan.hpp"
#include "core/world.hpp"

// Turns the plan's heights into rock, soil, water, paving and retaining walls.
void build_ground(World& world, const CityPlan& plan, std::uint64_t seed);

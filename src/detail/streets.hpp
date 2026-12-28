#pragma once

#include <cstdint>

#include "city/plan.hpp"

// Lamps along the roads, and wells, carts, crates and benches beside them.
void dress_streets(World& world, const CityPlan& plan, std::uint64_t seed);
// The market: a fountain ringed by at least twenty stalls.
void build_market(World& world, const CityPlan& plan, std::uint64_t seed);

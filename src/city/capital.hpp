#pragma once

#include <cstdint>

#include "city/plan.hpp"
#include "core/world.hpp"

// Returns the plan it followed, which the checks compare the result with.
CityPlan generate_capital(World& world, std::uint64_t seed);

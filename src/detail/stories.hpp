#pragma once

#include <cstdint>

#include "city/plan.hpp"

// Small scenes that hint at somebody's life: a burnt house, washing across an alley, a hidden shrine, a grave on a hill.
// (A roof under repair is part of the house it belongs to; the smugglers' cellar and the prisoner's hole are underground.)
void tell_stories(World& world, CityPlan& plan, std::uint64_t seed);

// A house after a fire, on a lot that gets no other building.
void burnt_house(World& world, const Lot& lot, std::uint64_t seed);

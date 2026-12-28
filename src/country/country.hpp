#pragma once

#include "core/world.hpp"
#include "country/atlas.hpp"

// Builds one region without a city: hills, woods, fields, a village, and the roads that pass through.
void generate_country(World& world, const Atlas& atlas);

#pragma once

#include "core/world.hpp"
#include "country/atlas.hpp"

// Fills any region of the endless world with whatever belongs there: the capital, a modern city, or countryside.
void generate_region(World& world, const Atlas& atlas, std::uint64_t seed);

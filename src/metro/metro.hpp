#pragma once

#include "core/world.hpp"
#include "country/atlas.hpp"

// Builds one region that holds a modern city: streets, towers, flats, shops, parks and suburbs. The freeways enter in
// the middle of each side and cross at the centre.
void generate_metro(World& world, const Atlas& atlas);

#pragma once

#include "core/world.hpp"
#include "country/atlas.hpp"

// Colours the region by its climate. Run it before anything is built, so that builders can change parts of it.
void choose_biomes(World& world, const Atlas& atlas);

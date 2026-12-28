#pragma once

#include <vector>

#include "core/world.hpp"
#include "country/atlas.hpp"

namespace nature {
struct Cavern;
}

// Builds one region without a city: hills, woods, fields, a village, and the roads that pass through. Tells which caves it
// dug, for those who want to check them.
void generate_country(World& world, const Atlas& atlas, std::vector<nature::Cavern>* caverns = nullptr);

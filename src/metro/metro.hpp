#pragma once

#include <vector>

#include "core/world.hpp"
#include "country/atlas.hpp"
#include "metro/kit.hpp"

// Builds one region that holds a modern city: streets, towers, homes, public buildings and a green edge, laid out as
// metro/layout.hpp says. The freeways enter in the middle of each side and cross at the centre. If `spots` is given, it
// receives every place that people should be able to walk to.
void generate_metro(World& world, const Atlas& atlas, std::vector<metro::Spot>* spots = nullptr);

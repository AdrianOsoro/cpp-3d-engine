#pragma once

#include <vector>

#include "core/world.hpp"
#include "country/atlas.hpp"
#include "metro/kit.hpp"

// Builds the region of Melbourne. If `spots` is given, it receives every place that people should be able to walk to.
void generate_melbourne(World& world, const Atlas& atlas, std::vector<metro::Spot>* spots = nullptr);

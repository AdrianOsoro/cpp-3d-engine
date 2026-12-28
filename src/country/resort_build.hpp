// Levels the ground for seaside resorts and lighthouses, and builds them.
#pragma once

#include "city/plan.hpp"
#include "core/world.hpp"
#include "country/resort.hpp"

// These change the land and mark what they claim; run them before roads are cut and ground is laid.
void level_resort(const Resort& resort, Map<float>& height, Map<unsigned char>& used);
void level_lighthouse(const Lighthouse& light, int region_x0, int region_z0, Map<float>& height, Map<unsigned char>& used);

void build_resort(World& world, const Resort& resort);
void build_lighthouse(World& world, const Lighthouse& light);

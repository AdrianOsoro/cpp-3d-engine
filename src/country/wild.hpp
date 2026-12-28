// What grows wild in the countryside, from snowy spruce woods to palms round a desert pool.
#pragma once

#include <functional>
#include <vector>

#include "core/world.hpp"
#include "country/surface.hpp"

// A pool in the desert. Coordinates are within the region; `y` is the ground round it and the water's surface.
struct Oasis {
    int x, z, radius, y;
};

using FreeColumn = std::function<bool(int x, int z)>;  // nothing is built here and no road is near

// Digs the pools into `height`, so run it before the ground is laid.
std::vector<Oasis> dig_oases(const World& world, const Atlas& atlas, const Weather& weather, Map<float>& height, const FreeColumn& is_free);
void fill_oases(World& world, const std::vector<Oasis>& oases, std::uint64_t seed);
void grow_wild(World& world, const Atlas& atlas, const Weather& weather, const Map<float>& height, const Map<unsigned char>& used, const FreeColumn& is_free, Rng rng);
// `y` is the first block of the trunk.
void grow_palm(World& world, int x, int y, int z, Rng rng);

// The trees of the wild woods, from saplings to giants, and what lies about under them.
#pragma once

#include <cstdint>

#include "core/world.hpp"

namespace nature {

enum class WildTree : std::uint8_t {
    old_oak, beech, giant_oak, tall_birch, young_birch, scots_pine, dark_spruce, giant_spruce, small_spruce,
    blossom, maple_red, maple_orange, maple_yellow, poplar, jungle, giant_jungle, bamboo, dead, shrub, juniper, willow, alder,
};

// How far a tree's leaves reach from its trunk at most.
int reach_of(WildTree kind);
// Grows one with its trunk's lowest block at y. Parts outside the region are left out, so a tree near a border can be
// grown in both regions.
void grow_wild_tree(World& world, int x, int y, int z, WildTree kind, Rng rng);

}  // namespace nature

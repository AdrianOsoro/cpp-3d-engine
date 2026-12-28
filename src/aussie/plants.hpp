// Australian trees and shrubs, built for the purpose: tall pale trunks with high open crowns, and what grows under them.
#pragma once

#include "core/world.hpp"

namespace aussie {

enum class Plant : unsigned char {
    blue_gum,      // the common tall gum of Victoria: grey stocking, cream trunk
    ghost_gum,     // white all over
    red_gum,       // river red gum: broad, heavy, near water
    ironbark,      // black furrowed trunk
    mallee,        // many thin stems from one root
    mountain_ash,  // the giants of the wet ranges
    snow_gum,      // low and twisted, on the tops
    burnt_gum,     // black, with green tufts sprouting from the trunk
    dead_gum,      // a silver stag
    wattle,        // in flower
    bottlebrush,   // in flower
    banksia,
    she_oak,
    tree_fern,
    norfolk_pine,  // along esplanades
    grass_tree,
    lemon_tree,    // in every backyard
    street_tree,   // clipped and round, on nature strips
};

// How far its crown may reach from the trunk; trees keep this far from borders and buildings.
int reach_of(Plant plant);
// `y` is the first block of the trunk.
void grow(World& world, int x, int y, int z, Plant plant, Rng rng);

}  // namespace aussie

// The bush: what the ground looks like and what grows on it where the world is Australian.
#pragma once

#include <vector>

#include "city/plan.hpp"
#include "core/world.hpp"
#include "country/atlas.hpp"
#include "country/wild.hpp"

namespace aussie {

// Does any of this region lie in Australia?
bool touches(int x0, int z0);

// Trees may stand right across the border of a region, half in each. That only works if nothing else near a border
// depends on knowledge of one region alone, so whatever else is built stays this far from it.
inline constexpr int kBorderland = 28;

// A still water with a level bank: a billabong, bent like the river it once was, or a farm's dam. Within the region.
struct Pond {
    int x, z;
    double radius, turn;
    bool bent;
    int y;  // of the water and the bank
};
// Digs them into `height`, before the ground is laid.
std::vector<Pond> dig_ponds(const World& world, const Atlas& atlas, Map<float>& height, const FreeColumn& is_free);

// Repaints the ground that lay_ground made, then fills the ponds.
void dress_ground(World& world, const Map<float>& height, const Map<unsigned char>& used, const std::vector<Pond>& ponds);

// Marks the columns that are not for European plants.
Map<unsigned char> keep_european_plants_out(const World& world, const Map<unsigned char>& used);

// Gums, wattles, ferns, grass, boulders and fallen logs. The roads are those of the atlas that touch this region.
void grow_bush(World& world, const Atlas& atlas, const Map<float>& height, const Map<unsigned char>& used, const FreeColumn& is_free,
               const std::vector<std::shared_ptr<const Highway>>& roads);

}  // namespace aussie

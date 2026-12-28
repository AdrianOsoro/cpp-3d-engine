// What grows or lies in the bush, one piece at a time.
#pragma once

#include <vector>

#include "core/world.hpp"
#include "real/bush/landscapes.hpp"

namespace real::bush {

enum class Growth : std::uint8_t {
    ash, blue_gum, ghost_gum, red_gum, ironbark, mallee, snow_gum, dead_gum, wattle, banksia, she_oak, tree_fern, grass_tree,
    tea_tree, shrub, boulder,
    pine, cypress  // planted
};
// `y` is the first block above the ground. Nothing reaches further than 11 blocks.
void grow(World& world, int x, int y, int z, Growth what, Landscape landscape, Rock rock, Rng rng);
// How far away from walls it must stand.
int room_of(Growth what);

// Bare rock as it weathers in the open, and in layers where it was laid down in the sea.
class RockFace {
public:
    RockFace(World& world, Rock rock);
    BlockId at(int x, int y, int z) const;
    // Soft layers that the weather has eaten into. Only layered rock has them.
    bool soft(int x, int y, int z) const;

private:
    int layer(int x, int y, int z) const;
    Rock rock_;
    Mix solid_;
    std::vector<BlockId> layers_, streaks_;
};

}  // namespace real::bush

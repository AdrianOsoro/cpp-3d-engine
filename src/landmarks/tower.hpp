#pragma once

#include <string>
#include <vector>

#include "core/world.hpp"

struct TowerStyle {
    Mix wall;
    std::string trim_stairs = "stone_brick_stairs";
    std::string trim_wall = "stone_brick_wall";
    std::string step_slab = "stone_brick_slab";
    std::string floor = "spruce_planks";
    Mix roof;                 // used by the cone
    std::string roof_stairs;  // rim of the cone
    std::string banner;       // colour, or empty
};

// A doorway high up, such as where a wall walk meets the tower. `y` is the block people stand on.
struct TowerDoor {
    Dir side;
    int y;
};

// A round tower with a stair winding up inside it, floors to step off at, arrow slits, and either battlements or a
// pointed roof. `foot` is where its walls start underground, `floor_y` the height people walk in at. The stair is laid
// so that it passes every door in `upper` at the right height.
void round_tower(World& world, int cx, int cz, int foot, int floor_y, int top_y, int radius, const TowerStyle& style,
                 bool pointed, Dir door, const std::vector<TowerDoor>& upper = {});

TowerStyle stone_tower(World& world);

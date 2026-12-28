#pragma once

#include <cstdint>
#include <string>

#include "core/noise.hpp"
#include "core/world.hpp"

enum class Outline : std::uint8_t { box, chamfered, round, stepped, ell };
enum class Inside : std::uint8_t { offices, flats, shop };

struct TowerLook {
    Mix wall;         // piers and corners
    BlockId band;     // the edge of every floor
    BlockId window;
    int pier_every = 4;
    bool full_height_glass = false;
    std::string trim_stairs = "smooth_quartz_stairs";
    std::string awning = "red";
};

struct TowerPlan {
    int x0, z0, x1, z1;  // both ends included
    int ground;          // height of the pavement
    int floors;
    Outline outline;
    Inside inside;
    bool shops_below;
    Dir front;
};

// A building of stacked floors with lit, furnished rooms and a staircase to every one of them and the roof.
void build_tower(World& world, const TowerPlan& plan, const TowerLook& look, Rng rng);

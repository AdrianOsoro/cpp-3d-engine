// A lift shaft with doors and a call button on every floor. What makes it work is src/play/lifts.cpp, which recognises it
// by its blocks alone.
#pragma once

#include <vector>

#include "core/world.hpp"

struct LiftPlan {
    int x, z;                 // the wall block with the button, seen from the landing to the left or right of the doors
    Dir out;                  // from the shaft to the landing
    int doors;                // 1 or -1: along the wall, x or z grows or shrinks from the button to the doors
    std::vector<int> floors;  // the floor blocks' height, from the lowest up
    int top;                  // the highest layer of the walls; a lid closes the shaft above it
};

// The shaft is two by two inside; with its walls it takes four by four, one more to the side for the button.
void build_lift(World& world, const LiftPlan& plan);
// Every column that it needs, with the landing in front.
struct LiftFootprint {
    int x0, z0, x1, z1;
};
LiftFootprint footprint(const LiftPlan& plan);

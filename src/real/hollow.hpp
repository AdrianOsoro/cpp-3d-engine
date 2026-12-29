#pragma once

#include "core/world.hpp"

namespace real {

// Rock nobody can see costs a server as much as a street: takes away all stone that is further than this from anything else.
inline constexpr int kCrust = 10;

// Leaves the bedrock, so that whoever digs through the crust lands in a cave and does not fall out of the world, and a wall
// of stone along the region's border, because the ground next to it may lie lower. Call it when nothing more is dug.
void hollow_out(World& world);

}  // namespace real

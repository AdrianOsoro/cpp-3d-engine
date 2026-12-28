#pragma once

#include <string_view>

#include "core/world.hpp"

// Blocks are placed without updates, so the game will not join them up. This sets the states it would have chosen:
// stair corners, and the arms of fences, walls, panes and bars. Run it last.
void connect_blocks(World& world);

// Whether this block fills its cell, so that signs and torches can hang on every side of it.
bool is_sturdy(std::string_view state);

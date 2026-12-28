#pragma once

#include "core/world.hpp"

// Blocks are placed without updates, so the game will not join them up. This sets the states it would have chosen:
// stair corners, and the arms of fences, walls, panes and bars. Run it last.
void connect_blocks(World& world);

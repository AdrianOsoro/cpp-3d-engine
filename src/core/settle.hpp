#pragma once

#include "core/world.hpp"

// Gives plants the state the game would, so nothing changes once the world is live: leaves know how far they are from
// a trunk, and grass has died where a block covers it. Run after everything is placed.
void settle_plants(World& world);

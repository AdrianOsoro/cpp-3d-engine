// The words on signs, for the renderer: close to the game's layout, in simpler letters.
#pragma once

#include "core/extras.hpp"
#include "render/looks.hpp"

// Across from the reader's left and down from the board's upper edge, each from 0 to 1.
bool is_ink(const SignSide& side, double across, double down);
Colour ink_colour(Dye dye);

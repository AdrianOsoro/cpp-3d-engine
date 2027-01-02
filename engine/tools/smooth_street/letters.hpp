// Letters as strokes, for signs: our own drawing of capital letters, figures and a few signs. They stand out from what they are on, as letters of wood or metal do.
#pragma once

#include <string>
#include <string_view>

#include "engine/tools/smooth_street/solid.hpp"

namespace street {

// The middle of the text is at the front's place, and its foot on it. `high`: of a capital; `thick`: how far it stands out; `spread`: how wide apart, 1 as usual.
void write(Solid& to, Stuff stuff, const Front& front, std::string_view text, float high, float thick = 0.03F, float spread = 1, float bold = 0.15F);
// A name as it can be written with these letters: capitals without accents, and nothing that is not there.
std::string capitals(std::string_view name);
float width_of(std::string_view text, float high, float spread = 1);

}  // namespace street

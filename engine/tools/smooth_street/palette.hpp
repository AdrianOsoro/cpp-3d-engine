// All stuffs of one plain colour as one: a picture with a small square for each of them says its colour, how rough and metal it is and how it shines. So a bicycle of eight stuffs costs the card one
// call and not eight, and looks the same.
#pragma once

#include "engine/tools/smooth_street/looks.hpp"
#include "engine/tools/smooth_street/solid.hpp"
#include "engine/view/surface_maps.hpp"
#include "engine/view/texture.hpp"

namespace street {

bool is_plain(Stuff stuff);  // it has no picture, hides what is behind it, and has no holes
Solid with_palette(Solid solid);  // what is plain in it becomes Stuff::palette

struct PalettePictures {
    engine::Image colours, glow;
    engine::NumberImage rough_metal;
    float glows = 0;  // what white in `glow` stands for
};
PalettePictures palette_for(const Weather& weather);

}  // namespace street

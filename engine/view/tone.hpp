// From light, which has no upper end, to what a screen can show; and back. The same sums as in shaders/tone.glsl, which explains them, for painting
// without a graphics card and for finding out from a picture how much light there was. card_test compares the two.
#pragma once

#include "engine/base/maths.hpp"

namespace engine {

// An exposure below 0 means as much, but without the curve of film: the light as it is, cut off at white.
Vec3 to_screen(Vec3 light, float exposure);  // each 0..1
// The light that to_screen() has turned into this. Of full white one only knows that it was at least so much.
Vec3 to_light(Vec3 shown, float exposure);

}  // namespace engine

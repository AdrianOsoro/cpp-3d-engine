// The paint of real cars, all of it under clear varnish.
#pragma once

#include "engine/view/shape.hpp"

namespace lab {

// One colour through and through, as smooth as its varnish.
constexpr engine::Surface plain_paint(float red, float green, float blue) {
    return {.red = red, .green = green, .blue = blue, .rough = 0.08F, .varnish = 1, .varnish_rough = 0.01F};
}
// In this lie flakes of metal, which spread what they mirror: bright towards the light, and deep away from it.
constexpr engine::Surface flake_paint(float red, float green, float blue) {
    return {.red = red, .green = green, .blue = blue, .rough = 0.32F, .metal = 0.75F, .varnish = 1, .varnish_rough = 0.01F};
}

}  // namespace lab

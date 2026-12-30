// The fine pattern of asphalt, gravel or concrete, worked out instead of photographed: small stones pressed side by side.
#pragma once

#include <cstdint>

#include "engine/view/texture.hpp"

namespace engine {

struct Grain {
    int edge = 1024;          // points each way
    int stones = 256;         // so many each way, on kPatternMetres
    float uneven = 0.25F;     // how much lighter or darker one stone is than another: 0 to 1
    float gaps = 0.3F;        // how much darker it is between them: 0 to 1
    float spots = 0.1F;       // and how much soft spots of a quarter to a whole metre do
    std::uint32_t seed = 1;   // the same numbers give the same picture on every computer
};
// Fits to itself on all four sides. In the light it is a half on average, as Painter::use_patterns() asks for.
// Throws std::invalid_argument if there is not at least one stone, or not a point for each.
Image make_grain(const Grain& grain);

}  // namespace engine

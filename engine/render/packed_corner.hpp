// A shape's corner as the graphics card has it: 28 bytes instead of 48.
#pragma once

#include <array>
#include <cmath>
#include <cstdint>

#include "engine/view/shape.hpp"

namespace engine {

// What the card's programs read of each corner, in 28 bytes (card/shaders/corner.glsl). The place is as it was, for corners that bones move, or that change from picture to
// picture, have to lie as all others do. A direction is two numbers, folded onto a square (opened() below, for a shader to copy).
struct CardCorner {
    Vec3 at;
    std::array<std::int16_t, 2> normal{};
    std::uint32_t along = 0;  // the first number in the lower 16 bits; then one bit, 1 if `side` is -1; and the second in 15 bits
    std::array<float, 2> texture{};
    friend bool operator==(const CardCorner&, const CardCorner&) = default;
};
static_assert(sizeof(CardCorner) == 28);
CardCorner card_corner(const ShapeCorner& corner);
ShapeCorner corner_of(const CardCorner& corner);  // as the card reads it: normal and along are off by at most 0.0076 degrees

// Two numbers from -1 to 1 to a direction of length 1: Cigolle and others, "A Survey of Efficient Representations for Independent Unit Vectors" (2014).
inline Vec3 opened(float x, float y) {
    Vec3 out{x, y, 1 - std::abs(x) - std::abs(y)};
    if (out.z < 0) {
        out.x = (1 - std::abs(y)) * (x < 0 ? -1.0F : 1.0F);
        out.y = (1 - std::abs(x)) * (y < 0 ? -1.0F : 1.0F);
    }
    return unit(out);
}

}  // namespace engine

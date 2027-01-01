// A shape's corners in 24 bytes instead of 48, for the graphics card. What gets lost on the way is at most what is written here (packed_shape_test).
//
//   at       three numbers of 16 bits (SNORM) from the middle of a box to its sides: box.middle + box.half * v
//   side     32767 or -32767 in the fourth, so 1 or -1: the last number of ShapeCorner::along
//   normal   two numbers of 16 bits (SNORM), a direction folded onto a square (opened() below, for a shader to copy)
//   along    the same
//   texture  two floats, as they were: a picture may be laid a hundred times over a wall, and the two bytes less for each would cost that wall its sharpness
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/view/shape.hpp"

namespace engine {

struct PackedCorner {
    std::array<std::int16_t, 3> at{};
    std::int16_t side = 32767;
    std::array<std::int16_t, 2> normal{}, along{};
    std::array<float, 2> texture{};
    friend bool operator==(const PackedCorner&, const PackedCorner&) = default;
};
static_assert(sizeof(PackedCorner) == 24);

// What the card's programs read of each corner, in 28 bytes (card/shaders/corner.glsl). The place is as it was: so there is no box, and corners that bones move, or that change from picture to
// picture, lie as all others do.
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

struct PackedBox {
    Vec3 middle, half;  // no half is negative
    friend bool operator==(const PackedBox&, const PackedBox&) = default;
};
// Round all of these. Shapes that touch, and all levels of one shape, have to be packed in one box: then corners at one place stay at one place.
PackedBox box_round(std::span<const Shape* const> shapes);

struct PackedShape {
    PackedBox box;
    std::vector<PackedCorner> corners;
    std::vector<std::uint32_t> triangles;
    std::vector<SkinCorner> skin;   // 8 bytes each, as they were
    std::vector<ShapeExtra> extra;  // 12 bytes each, as they were: a second place and a colour, which few shapes have
};
// Throws std::invalid_argument if the shape does not fit (must_fit) or sticks out of the box. A normal need not be of length 1, but is afterwards; one that is nothing becomes straight up, and a
// direction along the picture that is nothing becomes x.
PackedShape packed(const Shape& shape, const PackedBox& box);
PackedShape packed(const Shape& shape);  // in a box of its own
Shape unpacked(const PackedShape& shape);

// How far off each can be at most.
struct PackedError {
    Vec3 at;              // metres, each way: a 130,000th of the box, and what a float cannot hold at that distance from the middle of the world
    float degrees = 0;    // normal and along
};
PackedError packed_error(const PackedBox& box);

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

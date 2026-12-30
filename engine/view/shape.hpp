// Shapes made of triangles: whatever is neither a block nor a box. A painter keeps a shape, and shows it many times, each time turned,
// larger or smaller, and in another colour.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/base/rotation.hpp"

namespace engine {

struct ShapeCorner {
    Vec3 at;                         // metres
    Vec3 normal{0, 1, 0};            // where the surface looks, of length 1
    std::array<float, 2> texture{};  // the place on a picture: to the right, and down
    std::array<float, 4> along{1, 0, 0, 1};  // the direction in which the first of those grows; the last is 1 or -1: the second grows along cross(normal, along) times it
};
static_assert(sizeof(ShapeCorner) == 48);

struct Shape {
    std::vector<ShapeCorner> corners;
    std::vector<std::uint32_t> triangles;  // three corners each, anticlockwise as seen from outside
};
// Throws std::invalid_argument if a triangle has a corner that is not there, or a number is not finite.
void must_fit(const Shape& shape);

struct Surface {
    float red = 1, green = 1, blue = 1;  // of linear light
    float rough = 1;                     // as in Material
    std::array<float, 3> shines{};       // light of its own, on top of what it throws back; 1 is as bright as a Material that glows
    float metal = 0;                     // as in Material. If the colour is black and it shines, it is a lamp and mirrors nothing
};
struct ShapeThing {
    Placement at;  // from the eye. It may make the shape larger or smaller, each way by another number, but not mirror it
    Surface surface;
};
static_assert(sizeof(ShapeThing) == 80);
Placement sized(const Placement& at, Vec3 size);  // first makes it so many times as large, then puts it there

// Of radius 1, round the middle. `parts` go round it, and half as many from pole to pole.
Shape ball(int parts);
// A ball cut in half, with a cylinder of `half_line` up and as much down between: upright, round the middle. `parts`: a multiple of four.
Shape capsule(float radius, float half_line, int parts);
// A box round the middle whose edges and corners are round. `half`: half of each edge, the round part and all; `parts` as for a capsule. A picture lies
// once round the sides, and once on the top and the bottom.
Shape rounded_box(Vec3 half, float round, int parts);
// Lies flat round the middle. `radius`: to the middle of the ring itself, which is `thick` from there to its surface.
Shape ring(float radius, float thick, int parts, int parts_across);

}  // namespace engine

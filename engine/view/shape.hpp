// Shapes made of triangles: whatever is neither a block nor a box. A painter keeps a shape, and shows it many times, each time turned,
// larger or smaller, and in another colour.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/base/rotation.hpp"
#include "engine/base/side.hpp"
#include "engine/view/surface_maps.hpp"

namespace engine {

struct ShapeCorner {
    Vec3 at;                         // metres
    Vec3 normal{0, 1, 0};            // where the surface looks, of length 1
    std::array<float, 2> texture{};  // the place on a picture: to the right, and down
    std::array<float, 4> along{1, 0, 0, 1};  // the direction in which the first of those grows; the last is 1 or -1: the second grows along cross(normal, along) times it
};
static_assert(sizeof(ShapeCorner) == 48);

struct SkinCorner {  // which bones a corner follows, and how much each: together 255. See animation/skeleton.hpp
    std::array<std::uint8_t, 4> bones{}, shares{255, 0, 0, 0};
    friend bool operator==(const SkinCorner&, const SkinCorner&) = default;
};
static_assert(sizeof(SkinCorner) == 8);

struct Shape {
    std::vector<ShapeCorner> corners;
    std::vector<std::uint32_t> triangles;  // three corners each, anticlockwise as seen from outside
    std::vector<SkinCorner> skin{};        // one for each corner of a shape that bends with bones; of any other, none
    std::vector<ShapeExtra> extra{};       // one for each corner, or none
};
// Throws std::invalid_argument if a triangle has a corner that is not there, a number is not finite, or its skin is not one.
void must_fit(const Shape& shape);
bool is_closed(std::span<const Vec3> places, std::span<const std::uint32_t> triangles);  // no edge of it ends in the air
bool is_closed(std::span<const ShapeCorner> corners, std::span<const std::uint32_t> triangles);
// How much of the box round its corners a closed shape takes up, from 0 to 1. A ball about half, a hull that has an outer and an inner wall next to nothing; below 0 if it is inside out.
float filled(std::span<const Vec3> places, std::span<const std::uint32_t> triangles);
std::vector<Vec3> places_of(std::span<const ShapeCorner> corners);

struct Surface {
    float red = 1, green = 1, blue = 1;  // of linear light
    float rough = 1;                     // as in Material
    std::array<float, 3> shines{};       // light of its own, on top of what it throws back; 1 is as bright as a Material that glows
    float metal = 0;                     // as in Material. If the colour is black and it shines, it is a lamp and mirrors nothing
    float clear = 0;                     // how much of the light that gets in passes through: 0 is solid, window glass about 0.9. Then it throws no shadow, and is clearer yet where its picture is.
                                         // With `holes` it is a leaf or thin cloth: not seen through, but lit through from behind
    float varnish = 0;                   // 1: under a clear, smooth layer that mirrors by itself, as the paint of a car
    float varnish_rough = 0.05F;
    float holes = 0;                     // where the fourth number of its picture is less than this, there is nothing, and what is left is seen from both sides: hair, leaves, a fence. 0: it is whole
};
struct ShapeThing {
    Placement at;  // from the eye. It may make the shape larger or smaller, each way by another number, but not mirror it
    Surface surface;
};
static_assert(sizeof(ShapeThing) == 96);
Placement sized(const Placement& at, Vec3 size);  // first makes it so many times as large, then puts it there

// Of radius 1, round the middle. `parts` go round it, and half as many from pole to pole.
Shape ball(int parts);
// A ball cut in half, with a cylinder of `half_line` up and as much down between: upright, round the middle. `parts`: a multiple of four.
Shape capsule(float radius, float half_line, int parts);
// A box round the middle with sharp edges: 24 corners, four to a side, so that each side is flat in the light too. `half`: half of each edge. One of {1, 1, 1}
// is enough for all boxes, each with a size of its own. A picture lies once on each side, upright on the walls. Throws std::invalid_argument if an edge is not above 0.
Shape sharp_box(Vec3 half);
// The same, side by side: two triangles more in `to`, for one side of the box between these corners.
void add_side(Shape& to, Vec3 low, Vec3 high, Side side);
// A box round the middle whose edges and corners are round. `half`: half of each edge, the round part and all; `parts` as for a capsule. A picture lies
// once round the sides, and once on the top and the bottom.
Shape rounded_box(Vec3 half, float round, int parts);
// A sawn beam along x round the middle: its long edges are a little round, its ends flat and sharp, so that several in one line look like one. A picture
// is `picture` metres wide and high; it lies along the beam, goes on round it, and begins at `from`, in pictures.
Shape timber(Vec3 half, float round, float picture, std::array<float, 2> from);
// Lies flat round the middle. `radius`: to the middle of the ring itself, which is `thick` from there to its surface.
Shape ring(float radius, float thick, int parts, int parts_across);
// Whatever a formula can say: the body of a car, a bottle, a hull. `at` gets how far it is round (anticlockwise as seen from above) and how far down, each
// from 0 to 1, and says where that point lies. Where the surface looks comes out of that; if it is all of one round, it closes without a seam in the light.
// Throws std::invalid_argument if there are fewer than three parts round or one down, or a point is not finite.
Shape bent(int parts_round, int parts_down, const std::function<Vec3(float round, float down)>& at);

}  // namespace engine

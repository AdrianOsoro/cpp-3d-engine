// Several shapes that are one thing, such as the paint and the chrome of a car, laid over each other so that one sees where they touch: corners at the same
// place, as far as floats can tell, are one point, whatever else differs. This is what simpler.hpp works on.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/render/exact.hpp"
#include "engine/view/shape.hpp"

namespace engine {

struct JoinedShapes {
    static constexpr std::uint32_t kNone = UINT32_MAX;

    std::vector<std::uint32_t> first_corner;  // of each shape, and one more at the end: a corner has the number that it has in its shape, and this on top
    std::vector<std::uint32_t> triangles;     // three corners each. Of corners that are the same in everything it is always the first. Triangles with two corners at one
                                              // place are left out, and of two with the same corners the second
    std::vector<std::uint32_t> shape_of;      // of each triangle
    std::vector<std::uint32_t> point_of;      // of each corner; kNone if no triangle uses it
    std::vector<Exact3> points;               // round the middle, in parts of `size`, so none is farther away than 1
    std::vector<std::uint32_t> piece_of;      // of each point: what hangs together by triangles is a piece
    std::vector<double> piece_size;           // from one end of its box to the other, in parts of `size`
    double size = 1;                          // metres
};
// Throws std::invalid_argument if one of them is no shape (must_fit), or they have more than 2^32 - 2 corners or 2^30 triangles together.
JoinedShapes joined(std::span<const Shape* const> shapes);

}  // namespace engine

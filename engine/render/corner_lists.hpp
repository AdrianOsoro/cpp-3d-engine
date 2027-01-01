// The lists of a Shape that have one entry for each corner. Whoever leaves out corners or puts them in another order asks here, so that a list which Shape
// gets one day has to be added here; and in collapse_surface.cpp if it is seen, and in packed_shape.cpp.
#pragma once

#include <compare>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/view/shape.hpp"

namespace engine {

// Corner i of the new shape is corner from[i] of the old one, with everything that belongs to it. The triangles are for the caller to fill.
Shape with_corners(const Shape& shape, std::span<const std::uint32_t> from);

// Any order of corners, perhaps of two shapes, in which those that are the same in everything are equal: then one of them will do.
std::partial_ordering order_of(const Shape& a, std::uint32_t corner_a, const Shape& b, std::uint32_t corner_b);

// The corners that triangles use, in the order in which the triangles come to them; the triangles are counted anew by it.
std::vector<std::uint32_t> in_order_of_use(std::span<std::uint32_t> triangles, std::size_t corners);

}  // namespace engine

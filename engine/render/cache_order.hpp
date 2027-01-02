// The order of triangles and corners for a graphics card. It keeps the last few corners that it has worked out; a triangle whose corners are among them costs it
// hardly anything. So triangles that share corners should follow each other, and corners should lie in memory in the order in which they are asked for.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/view/shape.hpp"

namespace engine {

inline constexpr std::size_t kCardKeeps = 16;  // corners. Cards differ and do not say; what is good for so few is good for more

struct OrderedShape {
    Shape shape;                      // the same triangles, each turned as it was. Corners that no triangle uses are gone
    std::vector<std::uint32_t> from;  // which corner of the old shape each one was
};
// Throws std::invalid_argument if the shape does not fit (must_fit). In time that grows only with the number of triangles.
OrderedShape in_cache_order(const Shape& shape, std::size_t keeps = kCardKeeps);

// How many corners a card works out for each triangle if it keeps the last `keeps`: 3 is the worst, 0.5 the best that a large smooth surface can have. 0 without triangles.
double misses_for_each(std::span<const std::uint32_t> triangles, std::size_t keeps = kCardKeeps);

}  // namespace engine

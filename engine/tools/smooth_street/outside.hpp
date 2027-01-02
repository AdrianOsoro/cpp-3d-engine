// What of a closed thing one can see from outside: a car whose windows are dark needs no seats.
#pragma once

#include <span>
#include <vector>

#include "engine/view/shape.hpp"

namespace street {

// For each shape of a thing and each of its corners: whether it is seen from any side or from above, with all of the shapes in the way. What is hidden by less than `slack` metres counts as seen.
std::vector<std::vector<bool>> seen_from_outside(std::span<const engine::Shape* const> shapes, float slack = 0.03F);
// Those of the triangles that have a corner that is seen.
std::vector<std::uint32_t> without_hidden(std::span<const std::uint32_t> triangles, const std::vector<bool>& seen);

}  // namespace street

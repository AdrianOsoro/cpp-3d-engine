// What someone looks at: the first thing in a line through the cells, and which of its sides.
#pragma once

#include <optional>

#include "engine/base/maths.hpp"
#include "engine/physics/bodies.hpp"

namespace engine {

struct Seen {
    Int3 cell;
    CellId id = kEmpty;       // kUnknown where the line leaves the loaded land
    Side side = Side::up;     // of the box that was met. Something new would be built in the cell beyond this side
    double distance = 0;      // metres
    Place at;                 // the point itself
};

// Meets everything that can be seen by its boxes, a flower or a sign too; liquids only if asked for. `direction` need not be
// of length one, but must not be zero.
std::optional<Seen> look_along(Ground& ground, Place from, Vec3 direction, double reach, bool stops_at_liquids = false);

}  // namespace engine

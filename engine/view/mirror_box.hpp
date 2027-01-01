// What smooth things mirror of a room or a yard, see Painter::mirror_around().
#pragma once

#include "engine/base/maths.hpp"

namespace engine {

// Within the box smooth things mirror what is seen from `from`, which lies in the middle of it best, and as if all that stood at the box's walls.
struct MirrorBox {
    Place from, low, high;
};

}  // namespace engine

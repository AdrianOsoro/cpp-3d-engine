// Where the picture is taken from, and what lies within it.
#pragma once

#include <array>

#include "engine/base/maths.hpp"

namespace engine {

struct Camera {
    Place eye;
    Vec3 forward{0, 0, -1}, right{1, 0, 0}, up{0, 1, 0};
    float half_width = 1, half_height = 1;  // of the picture, one metre in front of the eye
    float nearest = 0.1F;                   // what is closer than this is not drawn

    // `degrees` is the angle of view from left to right.
    static Camera looking(Place from, Place to, float degrees, int width, int height);

    // Whether any of a box may show. `low` and `high` count from the eye. A box just outside a corner of the picture may
    // still get a yes, which costs a little time but never a hole.
    bool sees(Vec3 low, Vec3 high) const;
};

}  // namespace engine

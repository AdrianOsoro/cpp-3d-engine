// Where the picture is taken from, and what lies within it.
#pragma once

#include <array>
#include <cstdint>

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

// The same answers as Camera::sees, to the last one, for whoever asks for hundreds of boxes in one picture: what hangs on the camera alone is
// worked out once, and the planes are looked at all together.
class Sight {
public:
    explicit Sight(const Camera& camera);
    bool sees(Vec3 low, Vec3 high) const {
        constexpr Planes kNone{};  // a number less nothing is that number in every lane; no function hands eight floats on, for how that goes hangs on the processor
        const Planes x = (right_ ? high.x - kNone : low.x - kNone) * x_, y = (up_ ? high.y - kNone : low.y - kNone) * y_, z = (back_ ? high.z - kNone : low.z - kNone) * z_;
        const Truths within = x + y + z >= least_;
        return (within[0] & within[1] & within[2] & within[3] & within[4]) != 0;
    }

private:
    static constexpr std::size_t kPlanes = 8;  // five, and three that let everything through
    using Planes [[gnu::vector_size(kPlanes * sizeof(float))]] = float;
    using Truths [[gnu::vector_size(kPlanes * sizeof(float))]] = std::int32_t;  // of each plane all bits or none

    Planes x_{}, y_{}, z_{}, least_{};  // of each plane the direction inward, and how far along it one has to be
    Truths right_{}, up_{}, back_{};    // whether a box reaches furthest inward at its high end
};

}  // namespace engine

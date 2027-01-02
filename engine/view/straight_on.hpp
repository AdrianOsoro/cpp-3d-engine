// What a surface that is no metal mirrors: so much of each colour straight on, and so much of all along itself.
#pragma once

#include <algorithm>

#include "engine/base/maths.hpp"

namespace engine {

struct StraightOn {
    Vec3 share{0.04F, 0.04F, 0.04F};
    float flat = 1;
};
// As glTF's KHR_materials_ior and KHR_materials_specular say it: how much slower light is in there, and how much of what it then mirrors is left.
inline StraightOn straight_on(float ior, float specular, Vec3 colour) {
    const float part = (ior - 1) / (ior + 1), share = part * part;
    const auto of = [&](float one) { return std::min(share * one, 1.0F) * specular; };
    return {{of(colour.x), of(colour.y), of(colour.z)}, specular};
}

}  // namespace engine

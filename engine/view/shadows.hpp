// Where the sun looks from: a few square pictures of the world as the sun sees it, each one larger and coarser than the one
// before (shadow maps in cascades). A place is in the shade if the picture shows something nearer to the sun there.
#pragma once

#include <array>
#include <span>

#include "engine/view/camera.hpp"

namespace engine {

inline constexpr int kShadowMaps = 3;
// Up to how many metres from the eye each one serves. Beyond the last, a cell under the open sky counts as sunny.
inline constexpr std::array<float, kShadowMaps> kShadowReach{28, 120, 480};

// All places count from the eye, so floats will do. A point p of the world lies in the picture at
//   x = dot(p - middle, right) / half_width, y = dot(p - middle, up) / half_width, both from -1 to 1,
// and its height towards the sun is dot(p - middle, to_sun). What throws a shadow may stand as high as `highest`.
struct ShadowView {
    Vec3 right, up, to_sun;
    Vec3 middle;
    float half_width = 1, highest = 1;
    float texel = 1;  // metres
    // Whether a box can throw a shadow into this picture. `low` and `high` count from the eye.
    bool needs(Vec3 low, Vec3 high) const;
};

// `size` is how many texels a picture is wide. Each one moves in steps of whole texels as the eye moves, and does not change
// when it turns: so the edges of shadows do not swim.
std::array<ShadowView, kShadowMaps> shadow_views(const Camera& camera, Vec3 to_sun, int size);

}  // namespace engine

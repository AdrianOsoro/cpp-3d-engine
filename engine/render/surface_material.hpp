// What a surface is made of, pictures and all: described once, kept, and from then on named by its MaterialId.
#pragma once

#include "engine/base/handles.hpp"
#include "engine/render/ids.hpp"
#include "engine/view/shape.hpp"

namespace engine {

struct SurfaceMaterial {
    Surface surface;
    TextureId colour{};  // the surface's colour is multiplied by it, and its fourth number is for `clear` and `holes`; none: plain
    TextureId relief{};  // none: smooth. It may have another size than `colour`
};
// Throws std::invalid_argument if a number is not finite or below 0, or a share of something, such as `metal`, is more than 1.
void must_fit(const SurfaceMaterial& material);

// Whoever keeps them. One that is not there, or no longer, looks like SurfaceMaterial{}: plain and white.
using SurfaceMaterials = Handles<MaterialId, SurfaceMaterial>;

}  // namespace engine

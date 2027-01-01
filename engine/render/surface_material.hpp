// What a surface is made of, pictures and all: described once, kept, and from then on named by its MaterialId.
#pragma once

#include <optional>

#include "engine/base/handles.hpp"
#include "engine/render/ids.hpp"
#include "engine/view/shape.hpp"
#include "engine/view/surface_maps.hpp"

namespace engine {

struct SurfaceMaterial {
    Surface surface;
    TextureId colour{};  // the surface's colour is multiplied by it, and its fourth number is for `clear` and `holes`; none: plain
    TextureId relief{};  // none: smooth. It may have another size than `colour`
    // If it is there, its numbers and pictures count, and not `colour`, `relief` and what Surface says of rough, metal, shines and holes. Without it all looks as it always did.
    std::optional<SurfaceMaps<TextureId>> maps{};
};
// Throws std::invalid_argument if a number is not finite or below 0, or a share of something, such as `metal`, is more than 1.
void must_fit(const SurfaceMaterial& material);

// Whoever keeps them. One that is not there, or no longer, looks like SurfaceMaterial{}: plain and white.
using SurfaceMaterials = Handles<MaterialId, SurfaceMaterial>;

}  // namespace engine

// Walls of cells for the light that surfaces throw on each other (bounced_light.hpp): that knows only triangles, and so cells, boxes of models and shapes stand
// in one and the same light.
//
// And what a glowing cell is in nature. The levels of cell_light.hpp make the look of a world of blocks: they fall evenly over 15 cells and get round every
// corner, which is much more light than such a lamp has, and a thing that is no cell throws no shadow in it. A scene that wants it as in nature gives the painter
// levels without glow and instead a Lamp for each such cell; what walls throw on comes from the probes.
#pragma once

#include <optional>
#include <span>

#include "engine/base/maths.hpp"
#include "engine/view/bounced_light.hpp"
#include "engine/view/lamps.hpp"
#include "engine/view/material.hpp"
#include "engine/voxel/mesh.hpp"

namespace engine {

// `corner`, `cell`: as in DrawItem, `materials`: as the painter has them. Glass and water let light through and are left out. `glow`: what a face shines with whose
// material glows; none: it does not, because a Lamp stands for it, and then such a face is left out as well, or the lamp would stand in its own light.
void add_cells(BouncedLight& light, const Mesh& mesh, Place corner, float cell, std::span<const Material> materials, const std::optional<Vec3>& glow);

// The lamp that sends as much light as a cube of one metre whose faces shine with `glow`, if so many of them stand free.
Lamp lamp_of_cell(Int3 cell, Vec3 glow, int free_sides);

}  // namespace engine

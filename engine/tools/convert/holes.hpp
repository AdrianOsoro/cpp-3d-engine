// The colour under the holes of a picture. Used by gltf_materials.cpp.
#pragma once

#include "engine/view/texture.hpp"

namespace convert {

// Where a picture has nothing, its colour is often black, or anything. Nobody sees it, but between two points and in the smaller pictures it mixes with what
// lies beside it: leaves would get dark edges and grow darker with distance. So those points get the colour of what is there around them.
void colour_holes(engine::Image& image);

}  // namespace convert

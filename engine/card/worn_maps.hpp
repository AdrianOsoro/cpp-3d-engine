// From the words of a material with SurfaceMaps to what the card reads of it.
#pragma once

#include <array>

#include "engine/card/textures.hpp"
#include "engine/card/worn_surfaces.hpp"
#include "engine/render/ids.hpp"
#include "engine/view/surface_maps.hpp"

namespace engine {

// Its five pictures, in the order in which the card knows them.
inline std::array<const PictureUse<TextureId>*, 5> pictures_of(const SurfaceMaps<TextureId>& maps) { return {&maps.colour, &maps.normals, &maps.rough_metal, &maps.shade, &maps.glow}; }
// `pictures`: those of them that are there.
MapPictures worn_pictures(const Surface& surface, const SurfaceMaps<TextureId>& maps, const std::array<TextureHandle, 5>& pictures);
WornMaps worn_maps(const SurfaceMaps<TextureId>& maps, const MapPictures& worn);

}  // namespace engine

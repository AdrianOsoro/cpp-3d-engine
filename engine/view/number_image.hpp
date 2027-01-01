// What a picture of numbers (surface_maps.hpp) is for whoever draws it: whether it fits, and the smaller ones made from it.
#pragma once

#include <vector>

#include "engine/view/surface_maps.hpp"

namespace engine {

void must_fit(const NumberImage& image);  // as for an Image

// The image itself, then half as wide and high each time, down to a single point, as for an Image. Shares are mixed as the numbers they are.
//
// Of normals also the first is made anew: each becomes as long as 1, and of the three numbers only x and y stay, for z follows from them. The third says how
// uneven the surface is within the point: 0 in the first, and in the smaller ones what got lost when normals that look different ways became one. It is the
// steepness of the bumps that are not seen any more, as in a Relief (1, which is 45 degrees, at most), and makes the surface rougher, or a distant wall would
// glitter. (Toksvig, "Mipmapping Normal Maps", 2005.) The fourth is 255.
std::vector<NumberImage> with_smaller_ones(const NumberImage& image);

}  // namespace engine

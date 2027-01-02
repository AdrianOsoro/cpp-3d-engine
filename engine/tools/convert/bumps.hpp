// The fine surface of a model from glTF: what its pictures of bumps, roughness and metal become with us, and which way pictures lie on it.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/view/relief.hpp"
#include "engine/view/shape.hpp"
#include "engine/view/texture.hpp"

namespace convert {

// `bumps`: red, green and blue are where the surface looks, to the right, up and out of the picture; `strength` makes them steeper or flatter.
// `rough`: green is how rough it is. Either may be missing. If they are not of one size, the relief is as large as the larger one.
engine::Relief relief_of(const engine::Image* bumps, float strength, const engine::Image* rough);

struct Metal {
    float mean = 1;
    bool mixed = false;  // some of it is metal and some is not
};
Metal metal_of(const engine::Image& picture);  // it is in the blue

// Says for each corner which way the picture lies there, from its places on it: ShapeCorner::along. A corner of which its triangles tell nothing stays.
void lay_pictures(std::span<engine::ShapeCorner> corners, std::span<const std::uint32_t> triangles);
// The same for a picture that lies elsewhere than ShapeCorner::texture says: `places` has one for each corner.
using Places = std::span<const std::array<float, 2>>;
void lay_pictures(std::span<engine::ShapeCorner> corners, Places places, std::span<const std::uint32_t> triangles);

// On the middle line of a car the picture of one side meets its mirror image. A corner there belongs to triangles on which the picture lies face up and to others on which it
// lies on its face, and the directions of the two would cancel out. So each such corner becomes two: `triangles` then name the second, which comes after all others.
// Returns of which corner each new one has to be a copy.
std::vector<std::uint32_t> split_mirrored(Places places, std::span<std::uint32_t> triangles);

}  // namespace convert

// The fine surface of a model from glTF: what its pictures of bumps, roughness and metal become with us, and which way pictures lie on it.
#pragma once

#include <cstdint>
#include <span>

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

}  // namespace convert

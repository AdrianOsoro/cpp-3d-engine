// What a surface is made of, point by point, as glTF 2.0 says it: pictures of how rough, how metal, how shaded and how bright it is, and which way it looks.
// What these say stands beside Surface, which has one number for all of a thing, and takes its place where it is there.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace engine {

// A picture of numbers and not of colours: what it holds is never turned into light, and smaller ones are made by mixing the numbers themselves.
struct NumberImage {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;  // from the upper left, row by row
    enum class Kind : std::uint8_t {
        shares,   // each from 0 to 1, and each of the four by itself
        normals,  // x to the right, y up, z out of the surface, each from -1 to 1 as 0 to 255. Smaller ones stay directions, and what got lost of them makes the surface rougher
    } kind = Kind::shares;
};

// How a picture goes on beyond its edge.
enum class PictureEdge : std::uint8_t { repeats, mirrored, ends };

// A picture on a surface. `Picture`: how whoever keeps it names it; {} or the like stands for none.
template <typename Picture>
struct PictureUse {
    Picture picture{};
    std::uint8_t set = 0;  // which places of a corner: 0 is ShapeCorner::texture, 1 is ShapeExtra::texture
    std::array<float, 6> moved{1, 0, 0, 0, 1, 0};  // right = m0 * u + m1 * v + m2, down = m3 * u + m4 * v + m5
    PictureEdge across = PictureEdge::repeats, down = PictureEdge::repeats;
    friend bool operator==(const PictureUse&, const PictureUse&) = default;
};

// How much of a surface is there. That is not Surface::clear, which is light that passes through something that is there and mirrors: glass.
enum class SurfaceAlpha : std::uint8_t { solid, cut, mixed };

// Each number is multiplied by what its picture says at a point; without a picture it holds everywhere.
template <typename Picture>
struct SurfaceMaps {
    PictureUse<Picture> colour;       // of a screen; the fourth number is how much is there. The factor is the colour of Surface
    PictureUse<Picture> normals;      // kind normals
    PictureUse<Picture> rough_metal;  // kind shares: green is rough, blue is metal
    PictureUse<Picture> shade;        // kind shares: red is how much of the light from all around arrives
    PictureUse<Picture> glow;         // of a screen
    float rough = 1, metal = 1;
    std::array<float, 3> glows{};  // linear, in the unit of Surface::shines
    float normal_scale = 1;        // of x and y, before it is made as long as 1 again
    float shade_strength = 1;      // 0: as if there were no such picture
    SurfaceAlpha alpha = SurfaceAlpha::solid;
    float opacity = 1, cut_at = 0.5F;
    bool both_sides = false;
    float ior = 1.5F, specular = 1;  // how much anything but metal mirrors: KHR_materials_ior and KHR_materials_specular
    std::array<float, 3> specular_colour{1, 1, 1};
    friend bool operator==(const SurfaceMaps&, const SurfaceMaps&) = default;
};

// What only some shapes have of their corners, beside ShapeCorner.
struct ShapeExtra {
    std::array<float, 2> texture{};                         // a second place on pictures
    std::array<std::uint8_t, 4> colour{255, 255, 255, 255};  // linear: the surface's colour is multiplied by it, and how much is there by the fourth
    friend bool operator==(const ShapeExtra&, const ShapeExtra&) = default;
};
static_assert(sizeof(ShapeExtra) == 12);

}  // namespace engine

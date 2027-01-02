// The relief of a surface: joints between bricks, the grain of wood, dents. The surface itself stays flat; only its light changes, as if it leaned
// this way and that. (Blinn, "Simulation of Wrinkled Surfaces", 1978; Mikkelsen, "Surface Gradient-Based Bump Mapping Framework", JCGT 2020.)
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "engine/view/texture.hpp"

namespace engine {

class Jobs;

// Each point has four bytes: how steeply it rises to the right and downwards (128 is level, 1 and 255 are 45 degrees); how uneven it is within the
// point; and how rough, as a part of the roughness of the thing that wears it.
struct Relief {
    int width = 0, height = 0;
    std::vector<std::uint8_t> points;
};
void must_fit(const Relief& relief);  // as for an Image
std::uint8_t byte_of_slope(float slope);  // how a slope is written in a point; 1 is 45 degrees, and what is steeper becomes that

// `heights` in metres and `rough` from 0 to 1, both row by row from the upper left; without `rough` all of it is as rough as the thing. The picture covers
// `metres` each way, and fits to itself on all four sides. What is steeper than 45 degrees becomes 45.
// Throws std::invalid_argument if these do not fit together.
Relief make_relief(int width, int height, std::span<const float> heights, std::span<const float> rough, float metres);

// The relief itself, then half as wide and high each time, down to a single point. Slopes that cancel each other out must not make a surface smoother from
// afar: what gets lost of them is kept as unevenness, and makes it rougher. Else a brick wall would glitter. (Toksvig, "Mipmapping Normal Maps", 2005.)
std::vector<Relief> with_smaller_ones(Relief relief);

// What Painter::use_patterns() takes: pictures of one size, and as many reliefs, or none if all are level.
struct Patterns {
    std::vector<Image> images;
    std::vector<Relief> reliefs;
};
// The same, each with its smaller ones, for Painter::use_ready_patterns(). Making those takes longer than a frame may.
struct PatternLevels {
    std::vector<std::vector<Image>> images;
    std::vector<std::vector<Relief>> reliefs;
};
// Throws std::invalid_argument if there are reliefs, but not one for each picture.
PatternLevels with_smaller_ones(Patterns patterns, Jobs& jobs);

}  // namespace engine

// Pictures that lie on a surface, and the smaller ones made from them. Far away many points of a picture fall on one point of the screen;
// without a smaller picture that has already mixed them, it would flicker.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace engine {

struct Image {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;  // from the upper left, row by row, in the colours of a screen (sRGB). The fourth says how solid
};
inline constexpr int kMostTextureEdge = 8192;  // every graphics card that Vulkan knows takes as much, or nearly
// Both throw std::invalid_argument if it is empty, too large, or has not as many bytes as its size says.
void must_fit(const Image& image);
void must_fit(int width, int height, std::size_t bytes);

// The image itself, then half as wide and high each time (rounded down, never less than 1), down to a single point. They are mixed as light,
// not as screen colours: black and white side by side are 188 from far away, as for the eye, and not 128, which would be far too dark.
// If a side is odd, each new point still takes its fair share of all old ones that it covers.
std::vector<Image> with_smaller_ones(const Image& image);

std::array<float, 3> mean_light(const Image& image);  // red, green and blue of all of it together, as light

float light_of(std::uint8_t screen);   // 0 to 1
std::uint8_t screen_of(float light);

// What Painter::use_patterns() takes covers so many metres of a surface, and then begins again.
inline constexpr float kPatternMetres = 4;

}  // namespace engine

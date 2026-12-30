#include "engine/view/texture.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>

#include "engine/view/halved.hpp"

namespace engine {

void must_fit(const Image& image) {
    if (image.width < 1 || image.height < 1 || image.width > kMostTextureEdge || image.height > kMostTextureEdge) {
        throw std::invalid_argument("a picture of " + std::to_string(image.width) + " x " + std::to_string(image.height) + " points; it can have 1 to " + std::to_string(kMostTextureEdge) + " each way");
    }
    if (image.rgba.size() != kNumbersEach * static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height)) {
        throw std::invalid_argument("a picture has not as many bytes as its size says");
    }
}

// The two curves of the sRGB standard, IEC 61966-2-1.
float light_of(std::uint8_t screen) {
    const float c = static_cast<float>(screen) / 255;
    return c <= 0.04045F ? c / 12.92F : std::pow((c + 0.055F) / 1.055F, 2.4F);
}
std::uint8_t screen_of(float light) {
    const float l = std::clamp(light, 0.0F, 1.0F);
    return static_cast<std::uint8_t>(std::lround(255 * (l <= 0.0031308F ? l * 12.92F : 1.055F * std::pow(l, 1 / 2.4F) - 0.055F)));
}

std::vector<Image> with_smaller_ones(const Image& image) {
    must_fit(image);
    std::array<float, 256> light{};
    for (std::size_t i = 0; i < light.size(); ++i) {
        light[i] = light_of(static_cast<std::uint8_t>(i));
    }
    Numbers now{image.width, image.height, {}};
    now.all.reserve(image.rgba.size());
    for (std::size_t i = 0; i < image.rgba.size(); ++i) {
        now.all.push_back(i % kNumbersEach == 3 ? static_cast<float>(image.rgba[i]) / 255 : light[image.rgba[i]]);
    }
    std::vector<Image> out{image};
    while (now.width > 1 || now.height > 1) {
        now = halved(now);  // from the exact sums, so that rounding does not add up
        Image& small = out.emplace_back(Image{now.width, now.height, {}});
        small.rgba.reserve(now.all.size());
        for (std::size_t i = 0; i < now.all.size(); ++i) {
            small.rgba.push_back(i % kNumbersEach == 3 ? static_cast<std::uint8_t>(std::lround(std::clamp(now.all[i], 0.0F, 1.0F) * 255)) : screen_of(now.all[i]));
        }
    }
    return out;
}

}  // namespace engine

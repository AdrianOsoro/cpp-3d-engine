#include "engine/view/texture.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>

#include "engine/view/halved.hpp"

namespace engine {

void must_fit(int width, int height, std::size_t bytes) {
    if (width < 1 || height < 1 || width > kMostTextureEdge || height > kMostTextureEdge) {
        throw std::invalid_argument("a picture of " + std::to_string(width) + " x " + std::to_string(height) + " points; it can have 1 to " + std::to_string(kMostTextureEdge) + " each way");
    }
    if (bytes != kNumbersEach * static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) {
        throw std::invalid_argument("a picture has not as many bytes as its size says");
    }
}
void must_fit(const Image& image) { must_fit(image.width, image.height, image.rgba.size()); }

// The two curves of the sRGB standard, IEC 61966-2-1.
float light_of(std::uint8_t screen) {
    const float c = static_cast<float>(screen) / 255;
    return c <= 0.04045F ? c / 12.92F : std::pow((c + 0.055F) / 1.055F, 2.4F);
}
std::uint8_t screen_of(float light) {
    const float l = std::clamp(light, 0.0F, 1.0F);
    return static_cast<std::uint8_t>(std::lround(255 * (l <= 0.0031308F ? l * 12.92F : 1.055F * std::pow(l, 1 / 2.4F) - 0.055F)));
}

std::array<float, 3> mean_light(const Image& image) {
    must_fit(image);
    std::array<std::array<std::size_t, 256>, 3> times{};  // how often each value is there: so each has to be turned into light only once
    for (std::size_t i = 0; i < image.rgba.size(); i += kNumbersEach) {
        for (std::size_t colour = 0; colour < 3; ++colour) {
            ++times[colour][image.rgba[i + colour]];
        }
    }
    std::array<float, 3> mean{};
    const std::size_t points = image.rgba.size() / kNumbersEach;
    for (std::size_t colour = 0; colour < 3; ++colour) {
        double sum = 0;
        for (std::size_t value = 0; value < 256; ++value) {
            sum += static_cast<double>(times[colour][value]) * static_cast<double>(light_of(static_cast<std::uint8_t>(value)));
        }
        mean[colour] = static_cast<float>(sum / static_cast<double>(points));
    }
    return mean;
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

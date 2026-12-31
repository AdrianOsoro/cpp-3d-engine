#include "engine/view/texture.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <ranges>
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

namespace {

Numbers halved_with_holes(const Numbers& from) {
    Numbers there = from;
    for (std::size_t i = 0; i < there.all.size(); ++i) {
        there.all[i] *= i % kNumbersEach == 3 ? 1 : from.all[i / kNumbersEach * kNumbersEach + 3];
    }
    there = halved(there);
    Numbers out = halved(from);
    for (std::size_t i = 0; i < out.all.size(); ++i) {
        const float solid = out.all[i / kNumbersEach * kNumbersEach + 3];
        out.all[i] = i % kNumbersEach == 3 || solid <= 0 ? out.all[i] : there.all[i] / solid;
    }
    return out;
}

}  // namespace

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
    // Where a picture has holes, only what is there gives its colour: black nothing beside a leaf must not darken it from afar.
    const bool holed = std::ranges::any_of(std::views::iota(std::size_t{0}, image.rgba.size() / kNumbersEach), [&](std::size_t i) { return image.rgba[i * kNumbersEach + 3] < 255; });
    std::vector<Image> out{image};
    while (now.width > 1 || now.height > 1) {
        now = holed ? halved_with_holes(now) : halved(now);  // from the exact sums, so that rounding does not add up
        Image& small = out.emplace_back(Image{now.width, now.height, {}});
        small.rgba.reserve(now.all.size());
        for (std::size_t i = 0; i < now.all.size(); ++i) {
            small.rgba.push_back(i % kNumbersEach == 3 ? static_cast<std::uint8_t>(std::lround(std::clamp(now.all[i], 0.0F, 1.0F) * 255)) : screen_of(now.all[i]));
        }
    }
    return out;
}

}  // namespace engine

#include "engine/view/texture.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>

namespace engine {

namespace {

constexpr std::size_t kNumbers = 4;

struct Light {
    int width, height;
    std::vector<float> rgba;
};

// Along one side: which old points a new one covers, and how much of each. They add up to 1.
struct Share {
    std::size_t first;
    std::vector<float> parts;
};
std::vector<Share> shares(int from, int to) {
    std::vector<Share> out;
    const double each = static_cast<double>(from) / to;
    for (int i = 0; i < to; ++i) {
        const double begin = i * each, end = std::min((i + 1) * each, static_cast<double>(from));
        Share share{static_cast<std::size_t>(begin), {}};
        for (auto old = static_cast<int>(share.first); old < from && old < end; ++old) {
            share.parts.push_back(static_cast<float>((std::min(end, old + 1.0) - std::max(begin, static_cast<double>(old))) / each));
        }
        out.push_back(std::move(share));
    }
    return out;
}

Light half(const Light& from) {
    Light to{std::max(from.width / 2, 1), std::max(from.height / 2, 1), {}};
    to.rgba.resize(kNumbers * static_cast<std::size_t>(to.width) * static_cast<std::size_t>(to.height));
    const std::vector<Share> across = shares(from.width, to.width), down = shares(from.height, to.height);
    std::size_t next = 0;
    for (const Share& rows : down) {
        for (const Share& columns : across) {
            for (std::size_t y = 0; y < rows.parts.size(); ++y) {
                for (std::size_t x = 0; x < columns.parts.size(); ++x) {
                    const std::size_t at = kNumbers * ((rows.first + y) * static_cast<std::size_t>(from.width) + columns.first + x);
                    for (std::size_t k = 0; k < kNumbers; ++k) {
                        to.rgba[next + k] += from.rgba[at + k] * rows.parts[y] * columns.parts[x];
                    }
                }
            }
            next += kNumbers;
        }
    }
    return to;
}

}  // namespace

void must_fit(const Image& image) {
    if (image.width < 1 || image.height < 1 || image.width > kMostTextureEdge || image.height > kMostTextureEdge) {
        throw std::invalid_argument("a picture of " + std::to_string(image.width) + " x " + std::to_string(image.height) + " points; it can have 1 to " + std::to_string(kMostTextureEdge) + " each way");
    }
    if (image.rgba.size() != kNumbers * static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height)) {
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
    Light now{image.width, image.height, {}};
    now.rgba.reserve(image.rgba.size());
    for (std::size_t i = 0; i < image.rgba.size(); ++i) {
        now.rgba.push_back(i % kNumbers == 3 ? static_cast<float>(image.rgba[i]) / 255 : light[image.rgba[i]]);
    }
    std::vector<Image> out{image};
    while (now.width > 1 || now.height > 1) {
        now = half(now);  // from the exact sums, so that rounding does not add up
        Image& small = out.emplace_back(Image{now.width, now.height, {}});
        small.rgba.reserve(now.rgba.size());
        for (std::size_t i = 0; i < now.rgba.size(); ++i) {
            small.rgba.push_back(i % kNumbers == 3 ? static_cast<std::uint8_t>(std::lround(std::clamp(now.rgba[i], 0.0F, 1.0F) * 255)) : screen_of(now.rgba[i]));
        }
    }
    return out;
}

}  // namespace engine

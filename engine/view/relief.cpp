#include "engine/view/relief.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>

#include "engine/view/halved.hpp"

namespace engine {

namespace {

constexpr float kLevel = 128, kSteps = 127;
std::uint8_t byte_of(float number) { return static_cast<std::uint8_t>(std::lround(std::clamp(number, 0.0F, 1.0F) * 255)); }
float slope_of(std::uint8_t byte) { return (static_cast<float>(byte) - kLevel) / kSteps; }

}  // namespace

void must_fit(const Relief& relief) { must_fit(relief.width, relief.height, relief.points.size()); }
std::uint8_t byte_of_slope(float slope) { return static_cast<std::uint8_t>(std::lround(kLevel + kSteps * std::clamp(slope, -1.0F, 1.0F))); }

Relief make_relief(int width, int height, std::span<const float> heights, std::span<const float> rough, float metres) {
    const std::size_t points = width > 0 && height > 0 ? static_cast<std::size_t>(width) * static_cast<std::size_t>(height) : 0;
    if (points == 0 || heights.size() != points || (!rough.empty() && rough.size() != points) || !(metres > 0)) {
        throw std::invalid_argument("a relief needs a height for each point, and as many or no roughnesses");
    }
    const auto at = [&](int x, int y) { return heights[static_cast<std::size_t>((y + height) % height) * static_cast<std::size_t>(width) + static_cast<std::size_t>((x + width) % width)]; };
    const float across = static_cast<float>(width) / (2 * metres), down = static_cast<float>(height) / (2 * metres);
    Relief out{width, height, {}};
    out.points.reserve(kNumbersEach * points);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            out.points.push_back(byte_of_slope((at(x + 1, y) - at(x - 1, y)) * across));
            out.points.push_back(byte_of_slope((at(x, y + 1) - at(x, y - 1)) * down));
            out.points.push_back(0);
            out.points.push_back(rough.empty() ? 255 : byte_of(rough[out.points.size() / kNumbersEach]));
        }
    }
    return out;
}

std::vector<Relief> with_smaller_ones(const Relief& relief) {
    must_fit(relief);
    // On the way each point carries its two slopes, the mean of their squares, and how rough it is: all of that can be mixed.
    Numbers now{relief.width, relief.height, {}};
    now.all.reserve(relief.points.size());
    for (std::size_t i = 0; i < relief.points.size(); i += kNumbersEach) {
        const float right = slope_of(relief.points[i]), down = slope_of(relief.points[i + 1]), uneven = static_cast<float>(relief.points[i + 2]) / 255;
        now.all.insert(now.all.end(), {right, down, right * right + down * down + uneven * uneven, static_cast<float>(relief.points[i + 3]) / 255});
    }
    std::vector<Relief> out{relief};
    while (now.width > 1 || now.height > 1) {
        now = halved(now);
        Relief& small = out.emplace_back(Relief{now.width, now.height, {}});
        small.points.reserve(now.all.size());
        for (std::size_t i = 0; i < now.all.size(); i += kNumbersEach) {
            const float right = now.all[i], down = now.all[i + 1], lost = std::max(now.all[i + 2] - right * right - down * down, 0.0F);
            small.points.insert(small.points.end(), {byte_of_slope(right), byte_of_slope(down), byte_of(std::sqrt(lost)), byte_of(now.all[i + 3])});
        }
    }
    return out;
}

}  // namespace engine

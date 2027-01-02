#include "engine/view/relief.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <utility>

#include "engine/base/jobs.hpp"
#include "engine/view/halved.hpp"
#include "engine/view/to_byte.hpp"

namespace engine {

namespace {

constexpr float kLevel = 128, kSteps = 127;
std::uint8_t byte_of(float number) { return nearest_byte(std::clamp(number, 0.0F, 1.0F) * 255); }
float slope_of(std::uint8_t byte) { return (static_cast<float>(byte) - kLevel) / kSteps; }

}  // namespace

void must_fit(const Relief& relief) { must_fit(relief.width, relief.height, relief.points.size()); }
std::uint8_t byte_of_slope(float slope) { return nearest_byte(kLevel + kSteps * std::clamp(slope, -1.0F, 1.0F)); }

Relief make_relief(int width, int height, std::span<const float> heights, std::span<const float> rough, float metres) {
    const std::size_t points = width > 0 && height > 0 ? static_cast<std::size_t>(width) * static_cast<std::size_t>(height) : 0;
    if (points == 0 || heights.size() != points || (!rough.empty() && rough.size() != points) || !(metres > 0)) {
        throw std::invalid_argument("a relief needs a height for each point, and as many or no roughnesses");
    }
    const auto row = [&](int y) { return heights.subspan(static_cast<std::size_t>((y + height) % height) * static_cast<std::size_t>(width), static_cast<std::size_t>(width)); };
    const float across = static_cast<float>(width) / (2 * metres), down = static_cast<float>(height) / (2 * metres);
    Relief out{width, height, std::vector<std::uint8_t>(kNumbersEach * points)};
    std::size_t point = 0;
    for (int y = 0; y < height; ++y) {
        const std::span<const float> here = row(y), above = row(y - 1), below = row(y + 1);
        for (std::size_t x = 0; x < here.size(); ++x, ++point) {
            const float left = here[x == 0 ? here.size() - 1 : x - 1], right = here[x + 1 == here.size() ? 0 : x + 1];
            std::uint8_t* const to = &out.points[kNumbersEach * point];
            to[0] = byte_of_slope((right - left) * across);
            to[1] = byte_of_slope((below[x] - above[x]) * down);
            to[3] = rough.empty() ? 255 : byte_of(rough[point]);
        }
    }
    return out;
}

std::vector<Relief> with_smaller_ones(Relief relief) {
    must_fit(relief);
    // On the way each point carries its two slopes, the mean of their squares, and how rough it is: all of that can be mixed.
    Numbers now{relief.width, relief.height, std::vector<float>(relief.points.size())};
    for (std::size_t i = 0; i < relief.points.size(); i += kNumbersEach) {
        const float right = slope_of(relief.points[i]), down = slope_of(relief.points[i + 1]), uneven = static_cast<float>(relief.points[i + 2]) / 255;
        now.all[i] = right, now.all[i + 1] = down, now.all[i + 2] = right * right + down * down + uneven * uneven, now.all[i + 3] = static_cast<float>(relief.points[i + 3]) / 255;
    }
    std::vector<Relief> out;
    out.push_back(std::move(relief));
    while (now.width > 1 || now.height > 1) {
        now = halved(now);
        Relief& small = out.emplace_back(Relief{now.width, now.height, std::vector<std::uint8_t>(now.all.size())});
        for (std::size_t i = 0; i < now.all.size(); i += kNumbersEach) {
            const float right = now.all[i], down = now.all[i + 1], lost = std::max(now.all[i + 2] - right * right - down * down, 0.0F);
            small.points[i] = byte_of_slope(right), small.points[i + 1] = byte_of_slope(down), small.points[i + 2] = byte_of(std::sqrt(lost)), small.points[i + 3] = byte_of(now.all[i + 3]);
        }
    }
    return out;
}

PatternLevels with_smaller_ones(Patterns patterns, Jobs& jobs) {
    const std::size_t images = patterns.images.size();
    if (!patterns.reliefs.empty() && patterns.reliefs.size() != images) {
        throw std::invalid_argument("patterns need a relief each, or none at all");
    }
    PatternLevels out{std::vector<std::vector<Image>>(images), std::vector<std::vector<Relief>>(patterns.reliefs.size())};
    jobs.for_each(images + patterns.reliefs.size(), [&](std::size_t i) {
        if (i < images) {
            out.images[i] = with_smaller_ones(std::move(patterns.images[i]));
        } else {
            out.reliefs[i - images] = with_smaller_ones(std::move(patterns.reliefs[i - images]));
        }
    });
    return out;
}

}  // namespace engine

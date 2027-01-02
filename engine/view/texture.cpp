#include "engine/view/texture.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>

#include "engine/view/halved.hpp"
#include "engine/view/to_byte.hpp"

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

namespace {

// The two curves of the sRGB standard, IEC 61966-2-1.
std::uint8_t screen_by_the_curve(float light) { return static_cast<std::uint8_t>(std::lround(255 * (light <= 0.0031308F ? light * 12.92F : 1.055F * std::pow(light, 1 / 2.4F) - 0.055F))); }

// The same, looked up: pictures have millions of points, and the curve costs each of them a power. It only ever rises, so all that has to be known is
// where each of the 256 values begins.
class ScreenTable {
public:
    ScreenTable() {
        constexpr std::uint32_t kOne = std::bit_cast<std::uint32_t>(1.0F);  // the bits of floats from 0 up are in the order of the floats
        for (std::size_t value = 1; value < 256; ++value) {
            std::uint32_t low = std::bit_cast<std::uint32_t>(begins_[value - 1]), high = kOne;  // that one is still less, this one is not
            while (high - low > 1) {
                const std::uint32_t middle = low + (high - low) / 2;
                (screen_by_the_curve(std::bit_cast<float>(middle)) < value ? low : high) = middle;
            }
            begins_[value] = std::bit_cast<float>(high);
        }
        begins_[256] = 2;  // nothing is as bright as that
        for (std::size_t i = 0; i < near_.size(); ++i) {
            near_[i] = screen_by_the_curve(static_cast<float>(i) / kSteps);
        }
    }
    std::uint8_t of(float light) const {
        const float l = light > 0 ? std::min(light, 1.0F) : 0.0F;
        const std::uint8_t value = near_[static_cast<std::size_t>(l * kSteps)];
        return static_cast<std::uint8_t>(value + (l >= begins_[value + std::size_t{1}] ? 1 : 0));
    }

private:
    static constexpr float kSteps = 4096;  // so fine that no step holds the beginnings of two values
    std::array<float, 257> begins_{};
    std::array<std::uint8_t, static_cast<std::size_t>(kSteps) + 1> near_{};
};
const ScreenTable& screen_table() {
    static const ScreenTable table;
    return table;
}

}  // namespace

float light_of(std::uint8_t screen) {
    const float c = static_cast<float>(screen) / 255;
    return c <= 0.04045F ? c / 12.92F : std::pow((c + 0.055F) / 1.055F, 2.4F);
}
std::uint8_t screen_of(float light) { return screen_table().of(light); }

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

std::vector<Image> with_smaller_ones(Image image) {
    must_fit(image);
    std::array<float, 256> light{};
    for (std::size_t i = 0; i < light.size(); ++i) {
        light[i] = light_of(static_cast<std::uint8_t>(i));
    }
    Numbers now{image.width, image.height, std::vector<float>(image.rgba.size())};
    for (std::size_t i = 0; i < image.rgba.size(); i += kNumbersEach) {
        for (std::size_t k = 0; k < 3; ++k) {
            now.all[i + k] = light[image.rgba[i + k]];
        }
        now.all[i + 3] = static_cast<float>(image.rgba[i + 3]) / 255;
    }
    const ScreenTable& screen = screen_table();
    std::vector<Image> out;
    out.push_back(std::move(image));
    while (now.width > 1 || now.height > 1) {
        now = halved(now);  // from the exact sums, so that rounding does not add up
        Image& small = out.emplace_back(Image{now.width, now.height, std::vector<std::uint8_t>(now.all.size())});
        for (std::size_t i = 0; i < now.all.size(); i += kNumbersEach) {
            for (std::size_t k = 0; k < 3; ++k) {
                small.rgba[i + k] = screen.of(now.all[i + k]);
            }
            small.rgba[i + 3] = nearest_byte(std::clamp(now.all[i + 3], 0.0F, 1.0F) * 255);
        }
    }
    return out;
}

}  // namespace engine

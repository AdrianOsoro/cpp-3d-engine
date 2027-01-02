#include "engine/still/film.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <format>
#include <fstream>
#include <stdexcept>

#include "engine/still/colours.hpp"
#include "engine/view/tone.hpp"

namespace engine::still {

float eye_used_to(const Light& light, float exposure, const EyeRules& rules) {
    // The mean of squares as large as the card looks at, 1/32 of the width each way, or a single bright pixel would count as much as there. Each has the
    // logarithm of its mean.
    const int edge = std::max(light.width / 64, 1);
    double sum = 0;
    int squares = 0;
    for (int top = 0; top < light.height; top += edge) {
        for (int left = 0; left < light.width; left += edge) {
            double bright = 0;
            int pixels = 0;
            for (int y = top; y < std::min(top + edge, light.height); ++y) {
                for (int x = left; x < std::min(left + edge, light.width); ++x, ++pixels) {
                    bright += static_cast<double>(brightness(light.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(light.width) + static_cast<std::size_t>(x)]));
                }
            }
            sum += std::log2(std::clamp(bright / pixels * static_cast<double>(exposure), 1e-5, 1e5)), ++squares;
        }
    }
    return squares > 0 ? eye_wants(rules, static_cast<float>(std::exp2(sum / squares))) : 1;
}

std::vector<std::uint8_t> shown(const Light& light, float exposure) {
    std::vector<std::uint8_t> out;
    out.reserve(3 * light.pixels.size());
    for (const Vec3 pixel : light.pixels) {
        const Vec3 screen = to_screen(pixel, exposure);
        for (const float one : {screen.x, screen.y, screen.z}) {
            out.push_back(static_cast<std::uint8_t>(std::lround(std::clamp(one, 0.0F, 1.0F) * 255)));
        }
    }
    return out;
}

void write_light(const std::filesystem::path& path, const Light& light) {
    static_assert(std::endian::native == std::endian::little);
    std::ofstream file(path, std::ios::binary);
    file << std::format("PF\n{} {}\n-1.0\n", light.width, light.height);  // below 0: the small bytes come first
    for (int y = light.height - 1; y >= 0; --y) {                          // from the bottom up, as that format has it
        for (int x = 0; x < light.width; ++x) {
            const Vec3 pixel = light.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(light.width) + static_cast<std::size_t>(x)];
            for (const float one : {pixel.x, pixel.y, pixel.z}) {
                file.write(std::bit_cast<std::array<char, sizeof(float)>>(one).data(), sizeof(float));
            }
        }
    }
    file.close();
    if (!file) {
        throw std::runtime_error(std::format("{} cannot be written", path.string()));
    }
}

}  // namespace engine::still

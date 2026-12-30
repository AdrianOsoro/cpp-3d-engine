#include "engine/view/grain.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <vector>

namespace engine {

namespace {

// From 0 to 1, always the same for the same numbers.
float chance(int x, int y, std::uint32_t kind) {
    std::uint32_t n = static_cast<std::uint32_t>(x) * 0x9e3779b1U ^ static_cast<std::uint32_t>(y) * 0x85ebca77U ^ kind * 0xc2b2ae3dU;
    n = (n ^ n >> 15) * 0x2c1b3c6dU;
    n = (n ^ n >> 12) * 0x297a2d39U;
    return static_cast<float>((n ^ n >> 15) >> 8) / 0x1p24F;
}

int around(int i, int many) { return (i % many + many) % many; }

// Soft spots, `many` across the picture. `u` and `v` go from 0 to 1.
float soft(float u, float v, int many, std::uint32_t kind) {
    const float x = u * static_cast<float>(many), y = v * static_cast<float>(many);
    const int i = static_cast<int>(x), j = static_cast<int>(y);
    const auto ease = [](float t) { return t * t * (3 - 2 * t); };
    const float a = ease(x - static_cast<float>(i)), b = ease(y - static_cast<float>(j));
    const auto at = [&](int dx, int dy) { return chance(around(i + dx, many), around(j + dy, many), kind); };
    return std::lerp(std::lerp(at(0, 0), at(1, 0), a), std::lerp(at(0, 1), at(1, 1), a), b);
}

}  // namespace

Image make_grain(const Grain& grain) {
    if (grain.stones < 1 || grain.edge < grain.stones || grain.edge > kMostTextureEdge) {
        throw std::invalid_argument("a grain needs a stone, and a point for each");
    }
    const auto edge = static_cast<std::size_t>(grain.edge);
    std::vector<float> light(edge * edge);
    double sum = 0;
    for (int y = 0; y < grain.edge; ++y) {
        for (int x = 0; x < grain.edge; ++x) {
            const float u = (static_cast<float>(x) + 0.5F) / static_cast<float>(grain.edge), v = (static_cast<float>(y) + 0.5F) / static_cast<float>(grain.edge);
            const float in_x = u * static_cast<float>(grain.stones), in_y = v * static_cast<float>(grain.stones);
            const int i = static_cast<int>(in_x), j = static_cast<int>(in_y);
            // One stone lies somewhere in each field. A point belongs to the nearest; where two are equally near is a gap.
            float nearest = 9, second = 9, own = 0;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const int a = around(i + dx, grain.stones), b = around(j + dy, grain.stones);
                    const float to_x = static_cast<float>(i + dx) + chance(a, b, grain.seed) - in_x, to_y = static_cast<float>(j + dy) + chance(a, b, grain.seed + 1) - in_y;
                    const float away = std::sqrt(to_x * to_x + to_y * to_y);
                    if (away < nearest) {
                        second = nearest;
                        nearest = away;
                        own = chance(a, b, grain.seed + 2);
                    } else {
                        second = std::min(second, away);
                    }
                }
            }
            const float gap = 1 - std::min((second - nearest) * 3, 1.0F);
            const float spots = 0.6F * soft(u, v, 4, grain.seed + 3) + 0.4F * soft(u, v, 16, grain.seed + 4) - 0.5F;
            const float here = std::max((1 + 2 * grain.uneven * (own - 0.5F)) * (1 - grain.gaps * gap) * (1 + 2 * grain.spots * spots), 0.0F);
            light[static_cast<std::size_t>(y) * edge + static_cast<std::size_t>(x)] = here;
            sum += static_cast<double>(here);
        }
    }
    const auto to_half = static_cast<float>(0.5 * static_cast<double>(light.size()) / sum);
    Image out{grain.edge, grain.edge, {}};
    out.rgba.reserve(4 * light.size());
    for (const float one : light) {
        const std::uint8_t grey = screen_of(one * to_half);
        out.rgba.insert(out.rgba.end(), {grey, grey, grey, 255});
    }
    return out;
}

}  // namespace engine

#include "engine/tools/lab/wet_road.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "engine/view/grain.hpp"
#include "engine/view/noise.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr int kEdge = 2048;

float smooth(float from, float to, float x) {
    const float t = std::clamp((x - from) / (to - from), 0.0F, 1.0F);
    return t * t * (3 - 2 * t);
}

// Soft spots, so many across the picture, without a seam at its edges.
float spots(float u, float v, int across, std::uint32_t kind) {
    const float x = u * static_cast<float>(across), y = v * static_cast<float>(across);
    const int i = static_cast<int>(x), j = static_cast<int>(y);
    const float a = smooth(0, 1, x - static_cast<float>(i)), b = smooth(0, 1, y - static_cast<float>(j));
    const auto at = [&](int dx, int dy) { return chance((i + dx) % across, (j + dy) % across, kind); };
    return std::lerp(std::lerp(at(0, 0), at(1, 0), a), std::lerp(at(0, 1), at(1, 1), a), b);
}

}  // namespace

Covering make_wet_road() {
    const Image stones = make_grain({.edge = kEdge, .stones = 1000, .uneven = 0.5F, .gaps = 0.45F, .spots = 0.05F, .seed = 11});
    Image out{kEdge, kEdge, {}};
    out.rgba.reserve(stones.rgba.size());
    std::vector<float> heights, rough;
    heights.reserve(std::size_t{kEdge} * kEdge), rough.reserve(std::size_t{kEdge} * kEdge);
    for (int y = 0; y < kEdge; ++y) {
        for (int x = 0; x < kEdge; ++x) {
            const float u = static_cast<float>(x) / kEdge, v = static_cast<float>(y) / kEdge, along = u * kWetRoadMetres, aside = std::abs(v - 0.5F) * kWetRoadMetres;
            const float stone = light_of(stones.rgba[(static_cast<std::size_t>(y) * kEdge + static_cast<std::size_t>(x)) * 4]) * 2;
            // How low the ground lies there: water runs to the gutters, and stands in the ruts of the wheels.
            const float low = 0.47F * spots(u, v, 5, 1) + 0.3F * spots(u, v, 13, 2) + 0.15F * spots(u, v, 37, 3) + 0.05F * spots(u, v, 150, 4);
            const float gutter = 0.2F * smooth(kWetRoadHalf - 1.1F, kWetRoadHalf, aside), rut = 0.06F * std::exp(-(aside - 1.4F) * (aside - 1.4F) / 0.18F);
            const float wet = low + gutter + rut, water = smooth(0.625F, 0.65F, wet), damp = smooth(0.4F, 0.62F, wet);
            float colour = 0.085F * stone;
            const float paint = aside < 0.055F && std::fmod(along, 6.0F) < 3 ? smooth(0.2F, 0.45F, spots(u, v, 90, 5) + 0.25F * stone) : 0.0F;
            colour = std::lerp(colour, 0.5F, paint);
            colour *= std::lerp(1.0F, 0.5F, damp) * std::lerp(1.0F, 0.6F, water);
            const std::uint8_t shade = screen_of(colour), blue = screen_of(colour * 1.05F);
            out.rgba.insert(out.rgba.end(), {shade, shade, blue, 255});
            heights.push_back((1 - water) * (0.0008F * std::min(stone, 1.6F) + 0.001F * paint));
            rough.push_back(std::lerp(std::lerp(0.85F, 0.34F, damp), 0.035F, water));
        }
    }
    return {std::move(out), make_relief(kEdge, kEdge, heights, rough, kWetRoadMetres)};
}

}  // namespace lab

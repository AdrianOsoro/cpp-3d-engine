#include "engine/tools/lab/wet_ground.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/tools/lab/soft_spots.hpp"
#include "engine/view/grain.hpp"
#include "engine/view/noise.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr int kEdge = 2048;

// Chewing gum, trodden flat and black with the years: where, and how wide.
struct Gum {
    float u, v, half;
};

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
            const float low = 0.47F * soft_spots(u, v, 5, 5, 1) + 0.3F * soft_spots(u, v, 13, 13, 2) + 0.15F * soft_spots(u, v, 37, 37, 3) + 0.05F * soft_spots(u, v, 150, 150, 4);
            const float gutter = 0.2F * soft_step(kWetRoadHalf - 1.1F, kWetRoadHalf, aside), rut = 0.06F * std::exp(-(aside - 1.4F) * (aside - 1.4F) / 0.18F);
            const float wet = low + gutter + rut, water = soft_step(0.625F, 0.65F, wet), damp = soft_step(0.4F, 0.62F, wet);
            float colour = 0.085F * stone;
            const float paint = aside < 0.055F && std::fmod(along, 6.0F) < 3 ? soft_step(0.2F, 0.45F, soft_spots(u, v, 90, 90, 5) + 0.25F * stone) : 0.0F;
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

Covering make_wet_paving() {
    constexpr int kAcross = 6, kRows = 12;  // slabs of a metre by half a metre
    constexpr float kJoint = 0.004F, kWall = 3.2F;  // metres: half a joint; and where the houses begin
    constexpr float kPoint = kWetPavingMetres / kEdge;
    std::array<Gum, 60> gums{};
    for (std::size_t i = 0; i < gums.size(); ++i) {
        const int n = static_cast<int>(i);
        gums[i] = {0.02F + 0.96F * chance(n, 0, 31), 0.05F + 0.55F * chance(n, 1, 31), (0.009F + 0.012F * chance(n, 2, 31)) / kWetPavingMetres};
    }
    std::vector<float> trodden(std::size_t{kEdge} * kEdge);
    for (const Gum& gum : gums) {
        const int reach = static_cast<int>(gum.half * kEdge) + 2, middle_x = static_cast<int>(gum.u * kEdge), middle_y = static_cast<int>(gum.v * kEdge);
        for (int y = middle_y - reach; y <= middle_y + reach; ++y) {
            for (int x = middle_x - reach; x <= middle_x + reach; ++x) {
                const float far = std::hypot(static_cast<float>(x) / kEdge - gum.u, static_cast<float>(y) / kEdge - gum.v) / gum.half;
                trodden[static_cast<std::size_t>(y) * kEdge + static_cast<std::size_t>(x)] = 1 - soft_step(0.75F, 1.1F, far + 0.3F * chance(x / 5, y / 5, 32));
            }
        }
    }
    Image out{kEdge, kEdge, {}};
    out.rgba.reserve(trodden.size() * 4);
    std::vector<float> heights, rough;
    heights.reserve(trodden.size()), rough.reserve(trodden.size());
    for (int y = 0; y < kEdge; ++y) {
        for (int x = 0; x < kEdge; ++x) {
            const float u = static_cast<float>(x) / kEdge, v = static_cast<float>(y) / kEdge, from_kerb = v * kWetPavingMetres;
            const int row = y * kRows / kEdge;
            const float along = u * kAcross + (row % 2 == 0 ? 0.0F : 0.5F), in_row = v * kRows - static_cast<float>(row);
            const int slab = static_cast<int>(along) % kAcross;
            const float in_slab = along - std::floor(along);
            const float to_joint = std::min(std::min(in_slab, 1 - in_slab) * kWetPavingMetres / kAcross, std::min(in_row, 1 - in_row) * kWetPavingMetres / kRows);
            const float joint = 1 - soft_step(kJoint, kJoint + 2 * kPoint, to_joint), worn = 1 - soft_step(kJoint, 0.035F, to_joint);
            const float grain = chance(x, y, 33), fleck = soft_spots(u, v, 700, 700, 34), broad = 0.6F * soft_spots(u, v, 7, 7, 35) + 0.3F * soft_spots(u, v, 23, 23, 36) + 0.1F * soft_spots(u, v, 90, 90, 37);
            // Each slab has sunk a little its own way: some hold water, and those at the kerb hold more.
            const float sunk = 0.22F * (chance(slab, row, 38) - 0.5F), wet = broad + sunk + 0.12F * (1 - soft_step(0, 0.9F, from_kerb));
            const float water = soft_step(0.7F, 0.73F, wet) * (1 - 0.8F * joint), damp = soft_step(0.36F, 0.62F, wet);
            const float dirt = std::clamp(0.9F * soft_step(kWall - 0.9F, kWall, from_kerb + 0.5F * broad) + 0.35F * worn + 0.4F * soft_step(0.55F, 0.8F, soft_spots(u, v, 11, 11, 39)), 0.0F, 1.0F);
            const float gum = trodden[static_cast<std::size_t>(y) * kEdge + static_cast<std::size_t>(x)];
            float stone = 0.19F * (0.8F + 0.4F * chance(slab, row, 40)) * (0.86F + 0.16F * grain + 0.14F * fleck);
            stone *= std::lerp(1.0F, 0.5F, damp) * std::lerp(1.0F, 0.75F, water) * std::lerp(1.0F, 0.12F, joint);
            const Vec3 clean{stone * 0.96F, stone, stone * 1.06F}, dirty{stone * 0.66F, stone * 0.6F, stone * 0.46F};
            const Vec3 colour = (clean + (dirty - clean) * dirt) * (1 - 0.6F * gum);
            out.rgba.insert(out.rgba.end(), {screen_of(colour.x), screen_of(colour.y), screen_of(colour.z), 255});
            heights.push_back((1 - water) * (0.0005F * fleck + 0.0015F * (1 - worn) + 0.001F * gum) - 0.004F * joint);
            rough.push_back(std::lerp(std::lerp(std::lerp(0.8F, 0.36F, damp), 0.95F, 0.6F * dirt), 0.045F, water));
        }
    }
    return {std::move(out), make_relief(kEdge, kEdge, heights, rough, kWetPavingMetres)};
}

}  // namespace lab

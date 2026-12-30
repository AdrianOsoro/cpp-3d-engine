#include "engine/view/puff.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace engine {

namespace {

constexpr float kFullGlow = 1.9F;
constexpr int kLumps = 4;  // each way: the picture repeats after so many

float chance(int x, int y, int z, std::uint32_t which) {
    const auto wrapped = [](int i) { return static_cast<std::uint32_t>((i % kLumps + kLumps) % kLumps); };
    std::uint32_t h = wrapped(x) + 16 * wrapped(y) + 256 * wrapped(z) + 4096 * which;
    h = (h ^ (h >> 15)) * 0x2c1b3c6dU;
    h = (h ^ (h >> 12)) * 0x297a2d39U;
    return static_cast<float>((h ^ (h >> 15)) & 0xffffU) / 65535;
}

// 1 at the middle of a lump and 0 in the seams between them: one minus the way to the nearest of points strewn about (Worley's noise).
float lumps(Vec3 at) {
    const std::array<int, 3> cell{static_cast<int>(std::floor(at.x)), static_cast<int>(std::floor(at.y)), static_cast<int>(std::floor(at.z))};
    float nearest = 9;
    for (int i = 0; i < 27; ++i) {
        const int x = cell[0] + i % 3 - 1, y = cell[1] + i / 3 % 3 - 1, z = cell[2] + i / 9 - 1;
        const Vec3 off = Vec3{static_cast<float>(x) + chance(x, y, z, 1), static_cast<float>(y) + chance(x, y, z, 2), static_cast<float>(z) + chance(x, y, z, 3)} - at;
        nearest = std::min(nearest, dot(off, off));
    }
    return std::clamp(1 - std::sqrt(nearest), 0.0F, 1.0F);
}

// A number for each corner of a lattice, and smoothly from one to the next.
float hills(Vec3 at) {
    const float x = std::floor(at.x), y = std::floor(at.y), z = std::floor(at.z);
    const auto ease = [](float t) { return t * t * (3 - 2 * t); };
    const std::array<float, 3> part{ease(at.x - x), ease(at.y - y), ease(at.z - z)};
    float sum = 0;
    for (int i = 0; i < 8; ++i) {
        const int dx = i & 1, dy = i >> 1 & 1, dz = i >> 2;
        const float share = (dx == 1 ? part[0] : 1 - part[0]) * (dy == 1 ? part[1] : 1 - part[1]) * (dz == 1 ? part[2] : 1 - part[2]);
        sum += share * chance(static_cast<int>(x) + dx, static_cast<int>(y) + dy, static_cast<int>(z) + dz, 4);
    }
    return sum;
}

}  // namespace

Vec3 glow_of(float kelvin) {
    if (kelvin <= 900) {
        return {};
    }
    // Light of 610, 550 and 465 nanometres, against white paper in light of 6500 kelvin.
    const float green = 1.48F * std::exp(-2573 / kelvin), blue = 3.1F * std::exp(-7355 / kelvin);
    const float bright = 16 * std::pow((kelvin - 900) / 1500, 2.5F);
    const auto full = [&](float part) { return kFullGlow * (1 - std::exp(-bright * part / kFullGlow)); };
    return {full(1), full(green), full(blue)};
}

std::vector<unsigned char> puff_noise() {
    std::vector<unsigned char> out;
    out.reserve(static_cast<std::size_t>(2 * kPuffNoise * kPuffNoise * kPuffNoise));
    constexpr float kStep = static_cast<float>(kLumps) / kPuffNoise;
    for (int z = 0; z < kPuffNoise; ++z) {
        for (int y = 0; y < kPuffNoise; ++y) {
            for (int x = 0; x < kPuffNoise; ++x) {
                const Vec3 at{static_cast<float>(x) * kStep, static_cast<float>(y) * kStep, static_cast<float>(z) * kStep};
                out.push_back(static_cast<unsigned char>(lumps(at) * 255));
                out.push_back(static_cast<unsigned char>(hills(at) * 255));
            }
        }
    }
    return out;
}

}  // namespace engine

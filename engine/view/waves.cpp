#include "engine/view/waves.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace engine {

namespace {

constexpr int kEdge = static_cast<int>(Waves::kEdge);
constexpr int kCount = 90, kLongest = 3, kShortest = 34;  // waves to a square
constexpr float kSteep = 0.22F;                           // the slopes' usual size, before the shader makes them flatter

struct Slope {
    float east = 0, south = 0, square = 0;
};

std::int8_t packed(float value) { return static_cast<std::int8_t>(std::lround(std::clamp(value, -1.0F, 1.0F) * 127)); }

}  // namespace

Waves make_waves() {
    // Every wave fits a whole number of times into the square, so a table of one turn of the sine gives all of them exactly.
    std::array<float, Waves::kEdge> turn;
    for (std::size_t i = 0; i < turn.size(); ++i) {
        turn[i] = std::cos(static_cast<float>(i) * 2 * std::numbers::pi_v<float> / kEdge);
    }
    std::vector<Slope> slopes(Waves::kEdge * Waves::kEdge);
    std::uint32_t dice = 2463534242U;
    const auto next = [&](int below) {  // the same waves on every computer
        dice ^= dice << 13;
        dice ^= dice >> 17;
        dice ^= dice << 5;
        return static_cast<int>(dice % static_cast<std::uint32_t>(below));
    };
    for (int i = 0; i < kCount;) {
        const int east = next(2 * kShortest + 1) - kShortest, south = next(2 * kShortest + 1) - kShortest;
        const float often = std::hypot(static_cast<float>(east), static_cast<float>(south));
        // Few in the crosswise direction: wind blows from somewhere.
        const float with_wind = often == 0 ? 0 : (0.8F * static_cast<float>(east) + 0.6F * static_cast<float>(south)) / often;
        if (often < kLongest || often > kShortest || std::abs(with_wind) * 100 < static_cast<float>(next(100))) {
            continue;
        }
        ++i;
        const float steep = 1 / std::sqrt(often);  // short waves are lower, but steeper than their height says
        const int start = next(kEdge);
        for (int z = 0; z < kEdge; ++z) {
            for (int x = 0; x < kEdge; ++x) {
                const float at = turn[static_cast<std::size_t>((east * x + south * z + start) & (kEdge - 1))] * steep;
                Slope& to = slopes[static_cast<std::size_t>(z * kEdge + x)];
                to.east += at * static_cast<float>(east) / often;
                to.south += at * static_cast<float>(south) / often;
            }
        }
    }
    float squares = 0;
    for (const Slope& one : slopes) {
        squares += one.east * one.east + one.south * one.south;
    }
    const float scale = kSteep / std::sqrt(squares / static_cast<float>(slopes.size()));
    for (Slope& one : slopes) {
        one = {one.east * scale, one.south * scale, (one.east * one.east + one.south * one.south) * scale * scale};
    }
    Waves out;
    for (std::size_t edge = Waves::kEdge;; edge /= 2) {
        std::vector<Waves::Point>& level = out.levels.emplace_back();
        level.reserve(slopes.size());
        std::ranges::transform(slopes, std::back_inserter(level), [](const Slope& one) { return Waves::Point{packed(one.east), packed(one.south), packed(one.square), 0}; });
        if (edge == 1) {
            return out;
        }
        std::vector<Slope> smaller(edge * edge / 4);
        for (std::size_t i = 0; i < smaller.size(); ++i) {
            const std::size_t x = i % (edge / 2) * 2, z = i / (edge / 2) * 2;
            for (const std::size_t from : {z * edge + x, z * edge + x + 1, (z + 1) * edge + x, (z + 1) * edge + x + 1}) {
                smaller[i].east += slopes[from].east / 4;
                smaller[i].south += slopes[from].south / 4;
                smaller[i].square += slopes[from].square / 4;
            }
        }
        slopes = std::move(smaller);
    }
}

}  // namespace engine

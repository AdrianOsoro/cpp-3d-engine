#include "engine/view/water.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace engine {

namespace {

constexpr int kEdge = static_cast<int>(WaveMap::kEdge);
constexpr int kCount = 90, kLongest = 3, kShortest = 34;  // waves to a square
constexpr float kDownWind = 0.8F, kCrossWind = 0.6F;      // where the wind blows to in the square

struct Slope {
    float first = 0, second = 0, square = 0;
};

std::int8_t packed(float value) { return static_cast<std::int8_t>(std::lround(std::clamp(value, -1.0F, 1.0F) * 127)); }

std::vector<Slope> half_as_wide(const std::vector<Slope>& slopes, std::size_t edge) {
    std::vector<Slope> out(edge * edge / 4);
    for (std::size_t i = 0; i < out.size(); ++i) {
        const std::size_t x = i % (edge / 2) * 2, y = i / (edge / 2) * 2;
        for (const std::size_t from : {y * edge + x, y * edge + x + 1, (y + 1) * edge + x, (y + 1) * edge + x + 1}) {
            out[i].first += slopes[from].first / 4;
            out[i].second += slopes[from].second / 4;
            out[i].square += slopes[from].square / 4;
        }
    }
    return out;
}

}  // namespace

WaveMap make_waves() {
    // Every wave fits a whole number of times into the square, so a table of one turn of the cosine gives all of them exactly.
    std::array<float, WaveMap::kEdge> turn;
    for (std::size_t i = 0; i < turn.size(); ++i) {
        turn[i] = std::cos(static_cast<float>(i) * 2 * std::numbers::pi_v<float> / kEdge);
    }
    std::vector<Slope> slopes(WaveMap::kEdge * WaveMap::kEdge);
    std::uint32_t dice = 2463534242U;
    const auto next = [&](int below) {
        dice ^= dice << 13;
        dice ^= dice >> 17;
        dice ^= dice << 5;
        return static_cast<int>(dice % static_cast<std::uint32_t>(below));
    };
    for (int i = 0; i < kCount;) {
        const int first = next(2 * kShortest + 1) - kShortest, second = next(2 * kShortest + 1) - kShortest;
        const float often = std::hypot(static_cast<float>(first), static_cast<float>(second));
        // Few of them run across the wind.
        const float with_wind = often == 0 ? 0 : (kDownWind * static_cast<float>(first) + kCrossWind * static_cast<float>(second)) / often;
        if (often < kLongest || often > kShortest || std::abs(with_wind) * 100 < static_cast<float>(next(100))) {
            continue;
        }
        ++i;
        const float steep = 1 / std::sqrt(often);  // short waves are lower, but steeper than their height says
        const int start = next(kEdge);
        for (int y = 0; y < kEdge; ++y) {
            for (int x = 0; x < kEdge; ++x) {
                const float at = turn[static_cast<std::size_t>((first * x + second * y + start) & (kEdge - 1))] * steep;
                Slope& to = slopes[static_cast<std::size_t>(y * kEdge + x)];
                to.first += at * static_cast<float>(first) / often;
                to.second += at * static_cast<float>(second) / often;
            }
        }
    }
    float squares = 0;
    for (const Slope& one : slopes) {
        squares += one.first * one.first + one.second * one.second;
    }
    const float scale = WaveMap::kSteep / std::sqrt(squares / static_cast<float>(slopes.size()));
    for (Slope& one : slopes) {
        one = {one.first * scale, one.second * scale, (one.first * one.first + one.second * one.second) * scale * scale};
    }
    WaveMap out;
    for (std::size_t edge = WaveMap::kEdge; edge > 0; edge /= 2) {
        std::vector<WaveMap::Point>& level = out.levels.emplace_back();
        std::ranges::transform(slopes, std::back_inserter(level), [](const Slope& one) { return WaveMap::Point{packed(one.first), packed(one.second), packed(one.square), 0}; });
        slopes = half_as_wide(slopes, edge);
    }
    return out;
}

std::array<WavePlace, kWaveSizes> places_of_waves(const Water& water, Place eye, double seconds) {
    constexpr std::array<double, kWaveSizes> kAside{0, 0.45, -0.6};  // radians from the wind's direction
    const double wind = std::hypot(static_cast<double>(water.wind_east), static_cast<double>(water.wind_south));
    const double blows_to = wind > 0 ? std::atan2(static_cast<double>(water.wind_south), static_cast<double>(water.wind_east)) : 0;
    const double in_square = std::atan2(static_cast<double>(kCrossWind), static_cast<double>(kDownWind));
    std::array<WavePlace, kWaveSizes> out;
    for (std::size_t i = 0; i < kWaveSizes; ++i) {
        const double edge = static_cast<double>(kWaveEdges[i]), runs_to = blows_to + kAside[i], turned = runs_to - in_square;
        // In deep water a wave of length L runs at the root of g L / 2 pi, but no faster than the wind that made it. About twelve of the
        // waves that one notices most fit into a square.
        const double fast = std::min(wind, std::sqrt(9.81 * edge / 12 / (2 * std::numbers::pi)));
        const double east = eye.x - std::cos(runs_to) * fast * seconds, south = eye.z - std::sin(runs_to) * fast * seconds;
        const auto part = [&](double metres) {
            const double times = metres / edge;
            return static_cast<float>(times - std::floor(times));
        };
        out[i] = {static_cast<float>(std::cos(turned)), static_cast<float>(std::sin(turned)), part(east * std::cos(turned) + south * std::sin(turned)), part(south * std::cos(turned) - east * std::sin(turned))};
    }
    return out;
}

}  // namespace engine

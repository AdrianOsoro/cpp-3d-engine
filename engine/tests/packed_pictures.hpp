// Pictures of every kind that a game has, worked out, for the tests of packed pictures: with the card and without.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <vector>

#include "engine/tests/dice.hpp"
#include "engine/view/texture.hpp"

namespace packed_pictures {

using Point = std::array<std::uint8_t, 4>;
template <typename PointAt>
engine::Image picture(int width, int height, PointAt point_at) {
    engine::Image out{width, height, {}};
    out.rgba.reserve(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const Point p = point_at(x, y);
            out.rgba.insert(out.rgba.end(), p.begin(), p.end());
        }
    }
    return out;
}
inline std::uint8_t byte(float value) { return static_cast<std::uint8_t>(std::clamp(value, 0.0F, 255.0F) + 0.5F); }

// Paint of a car: a dark red that gets slowly lighter, a little more blue on the way.
inline engine::Image ramp(int edge) {
    return picture(edge, edge, [=](int x, int y) {
        const float t = static_cast<float>(x + y / 2) / static_cast<float>(edge);
        return Point{byte(90 + 60 * t), byte(12 + 25 * t), byte(20 + 40 * t), 255};
    });
}
inline engine::Image noise(int edge) {
    Dice dice{7};
    return picture(edge, edge, [&](int, int) {
        const auto one = [&] { return static_cast<std::uint8_t>(dice.next(256)); };
        return Point{one(), one(), one(), 255};
    });
}
// Strokes at all slants with soft edges, in two colours on a third.
inline engine::Image lettering(int edge) {
    return picture(edge, edge, [=](int x, int y) {
        const float u = static_cast<float>(x), v = static_cast<float>(y);
        const auto stroke = [](float off) { return std::clamp(2.5F - std::abs(off), 0.0F, 1.0F); };
        const float ring = stroke(std::hypot(std::fmod(u, 32.0F) - 16, std::fmod(v, 32.0F) - 16) - 10), slant = stroke((std::fmod(u + 2 * v, 40.0F) - 20) / 2.2F);
        const auto mixed = [&](float ground, float first, float second) { return byte((ground + (first - ground) * ring) * (1 - slant) + second * slant); };
        return Point{mixed(235, 20, 200), mixed(232, 30, 30), mixed(220, 90, 25), 255};
    });
}
// Leaves: green with a grain, holes between them with an edge of one or two points.
inline engine::Image leaves(int edge) {
    Dice dice{11};
    return picture(edge, edge, [&](int x, int y) {
        const float u = static_cast<float>(x), v = static_cast<float>(y), grain = static_cast<float>(dice.next(12));
        const float there = std::clamp((std::sin(u * 0.31F) + std::sin(v * 0.23F + u * 0.07F)) * 3 + 0.5F, 0.0F, 1.0F);
        return Point{byte(50 + 30 * std::sin(u * 0.1F) + grain), byte(110 + 35 * std::sin(v * 0.13F) + grain), byte(30 + grain), byte(255 * there)};
    });
}
// The normals of a ball, as a picture of normals holds them, and outside of it straight up.
inline engine::Image ball(int edge) {
    return picture(edge, edge, [=](int x, int y) {
        const float half = static_cast<float>(edge) / 2, u = (static_cast<float>(x) + 0.5F - half) / half, v = (static_cast<float>(y) + 0.5F - half) / half, squares = u * u + v * v;
        return squares >= 1 ? Point{128, 128, 255, 255} : Point{byte(127.5F + 127.5F * u), byte(127.5F - 127.5F * v), byte(127.5F + 127.5F * std::sqrt(1 - squares)), 255};
    });
}

// Of the numbers in `which`, in decibels: 20 is poor, 40 good, and from 50 on nobody sees a thing.
inline double likeness(const engine::Image& a, const engine::Image& b, const std::vector<std::size_t>& which) {
    double squares = 0;
    for (std::size_t i = 0; i < a.rgba.size(); i += 4) {
        for (const std::size_t c : which) {
            const double off = static_cast<double>(a.rgba[i + c]) - static_cast<double>(b.rgba[i + c]);
            squares += off * off;
        }
    }
    const double mean = squares / (static_cast<double>(a.rgba.size() / 4) * static_cast<double>(which.size()));
    return mean <= 0 ? 99 : 10 * std::log10(255.0 * 255.0 / mean);
}

}  // namespace packed_pictures

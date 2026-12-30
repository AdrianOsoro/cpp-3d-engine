#include "engine/tools/lab/made_looks.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace lab {

using namespace engine;

namespace {

constexpr int kEdge = 512;  // points of a picture each way

// From 0 to 1, always the same for the same three numbers.
float chance(int x, int y, int kind) {
    std::uint32_t n = static_cast<std::uint32_t>(x) * 0x9e3779b1U ^ static_cast<std::uint32_t>(y) * 0x85ebca77U ^ static_cast<std::uint32_t>(kind) * 0xc2b2ae3dU;
    n = (n ^ n >> 15) * 0x2c1b3c6dU;
    n = (n ^ n >> 12) * 0x297a2d39U;
    return static_cast<float>((n ^ n >> 15) >> 8) / 0x1p24F;
}
// Soft spots, `cells` across the picture, which go on without a seam where it begins again.
float spots(int x, int y, int across, int down, int kind) {
    const float u = static_cast<float>(x) * static_cast<float>(across) / kEdge, v = static_cast<float>(y) * static_cast<float>(down) / kEdge;
    const int i = static_cast<int>(u), j = static_cast<int>(v);
    const auto soft = [](float t) { return t * t * (3 - 2 * t); };
    const float a = soft(u - static_cast<float>(i)), b = soft(v - static_cast<float>(j));
    const auto at = [&](int dx, int dy) { return chance((i + dx) % across, (j + dy) % down, kind); };
    return std::lerp(std::lerp(at(0, 0), at(1, 0), a), std::lerp(at(0, 1), at(1, 1), a), b);
}

using Colour = std::array<float, 3>;  // of a screen, 0 to 1
Colour times(Colour c, float by) { return {c[0] * by, c[1] * by, c[2] * by}; }

struct Point {
    Colour colour;
    float high = 0;   // metres
    float rough = 1;  // as a part of the thing's own
};
template <typename PointAt>
Look look(PointAt point_at) {
    Image out{kEdge, kEdge, {}};
    out.rgba.reserve(std::size_t{4} * kEdge * kEdge);
    std::vector<float> heights, rough;
    for (int y = 0; y < kEdge; ++y) {
        for (int x = 0; x < kEdge; ++x) {
            const Point point = point_at(x, y);
            heights.push_back(point.high);
            rough.push_back(point.rough);
            for (const float c : point.colour) {
                out.rgba.push_back(static_cast<std::uint8_t>(std::lround(std::clamp(c, 0.0F, 1.0F) * 255)));
            }
            out.rgba.push_back(255);
        }
    }
    return {std::move(out), make_relief(kEdge, kEdge, heights, rough, kLookMetres)};
}
// How far a point is from the nearest edge of its field, in points.
int to_edge(int x, int y, int wide, int high) { return std::min({x % wide, wide - 1 - x % wide, y % high, high - 1 - y % high}); }
// A joint `deep` metres deep, and an edge that is round for so many points.
float raised(int from_edge, int joint, int round, float deep) {
    const float t = std::clamp(static_cast<float>(from_edge - joint + 1) / static_cast<float>(round), 0.0F, 1.0F);
    return deep * std::sqrt(1 - (1 - t) * (1 - t));
}

}  // namespace

Look tiles() {
    constexpr int kTile = kEdge / 4;
    return look([](int x, int y) {
        const int i = x / kTile, j = y / kTile;
        if (to_edge(x, y, kTile, kTile) < 2) {
            return Point{{0.33F, 0.32F, 0.31F}, 0, 1};
        }
        const float bright = 0.94F + 0.06F * chance(i, j, 1) + 0.07F * (spots(x, y, 16, 16, 2) - 0.5F) + 0.04F * (spots(x, y, 64, 64, 3) - 0.5F);
        const float worn = spots(x, y, 8, 8, 10);  // where many feet went it is dull
        return Point{times((i + j) % 2 == 0 ? Colour{0.80F, 0.77F, 0.71F} : Colour{0.40F, 0.44F, 0.47F}, bright), raised(to_edge(x, y, kTile, kTile), 2, 3, 0.003F), 0.35F + 0.45F * worn * worn};
    });
}
Look bricks() {
    constexpr int kWide = kEdge / 8, kHigh = kEdge / 16;  // 25 by 12.5 cm
    return look([](int x, int y) {
        const int row = y / kHigh, moved = (x + (row % 2) * kWide / 2) % kEdge;
        const float grain = spots(x, y, 128, 128, 4) - 0.5F;
        if (to_edge(moved, y, kWide, kHigh) < 2) {
            return Point{times({0.66F, 0.63F, 0.58F}, 1 + 0.15F * grain), 0.0012F * grain};
        }
        const float bright = 0.75F + 0.35F * chance(moved / kWide, row, 5) + 0.2F * grain;
        const float dents = 0.0018F * spots(x, y, 64, 64, 11) + 0.0012F * grain;
        return Point{times({0.64F, 0.31F + 0.05F * chance(moved / kWide, row, 6), 0.23F}, bright), raised(to_edge(moved, y, kWide, kHigh), 2, 3, 0.007F) + dents, 0.9F};
    });
}
Look planks() {
    constexpr int kHigh = kEdge / 8;
    return look([](int x, int y) {
        const int plank = y / kHigh;
        if (y % kHigh < 2) {
            return Point{{0.20F, 0.13F, 0.07F}, 0};
        }
        const float grain = 0.6F * spots(x, y, 4, 128, 7) + 0.4F * spots(x, y, 16, 256, 8);  // long and thin, along the plank
        const int edge = std::min(y % kHigh, kHigh - 1 - y % kHigh);
        return Point{times({0.70F, 0.56F, 0.41F}, 0.72F + 0.2F * chance(plank, 0, 9) + 0.25F * grain), raised(edge, 2, 4, 0.005F) + 0.0022F * grain, 0.8F + 0.2F * grain};
    });
}

// `joints`: whether it is laid in blocks.
Look pale_stone(bool joints) {
    constexpr int kWide = kEdge / 2, kHigh = kEdge / 4;
    return look([joints](int x, int y) {
        const int row = joints ? y / kHigh : 0, moved = joints ? (x + (row % 2) * kWide / 2) % kEdge : 0;
        const float soft = spots(x, y, 8, 8, 12) - 0.5F, grain = spots(x, y, 128, 128, 13) - 0.5F;
        const float bright = 0.9F + 0.08F * chance(moved / kWide, row, 14) + 0.12F * soft + 0.08F * grain;
        const int edge = joints ? to_edge(moved, y, kWide, kHigh) : kHigh;
        return Point{times({0.80F, 0.75F, 0.66F}, edge < 2 ? 0.7F : bright), raised(edge, 2, 4, 0.008F) + 0.002F * soft + 0.0012F * grain, 0.9F};
    });
}
Look stones() { return pale_stone(true); }
Look cut_stone() { return pale_stone(false); }
Look sheet() {
    return look([](int, int) { return Point{{1, 1, 1}}; });
}
Look roof_tiles() {
    constexpr int kWide = kEdge / 8, kHigh = kEdge / 8;
    return look([](int x, int y) {
        const int row = y / kHigh, moved = (x + (row % 2) * kWide / 2) % kEdge;
        const float down = static_cast<float>(y % kHigh) / kHigh, side = 2 * static_cast<float>(moved % kWide) / kWide - 1;
        const float bright = 0.75F + 0.3F * chance(moved / kWide, row, 15) + 0.15F * (spots(x, y, 64, 64, 16) - 0.5F);
        const bool gap = moved % kWide < 2 || y % kHigh < 2;  // the row above throws its shadow there
        return Point{times({0.36F, 0.33F, 0.35F}, gap ? 0.45F : bright), 0.018F * down + 0.006F * (1 - side * side) + 0.0008F * spots(x, y, 128, 128, 17), 0.75F};
    });
}
Look plain() {
    return look([](int x, int y) {
        const float soft = spots(x, y, 16, 16, 18) - 0.5F, grain = spots(x, y, 256, 256, 19) - 0.5F;
        const float bright = 0.97F + 0.04F * soft;
        return Point{{bright, bright, bright}, 0.0006F * grain + 0.0015F * soft, 0.92F + 0.16F * soft};
    });
}

}  // namespace lab

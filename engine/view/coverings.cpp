#include "engine/view/coverings.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <numeric>
#include <stdexcept>
#include <utility>
#include <vector>

#include "engine/view/noise.hpp"
#include "engine/view/to_byte.hpp"

namespace engine {

namespace {

constexpr int kEdge = 512;  // points of a picture each way

// Soft spots, `cells` across the picture, which go on without a seam where it begins again.
float spots(int x, int y, int across, int down, std::uint32_t kind) {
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
Covering covering(PointAt point_at) {
    Image out{kEdge, kEdge, {}};
    out.rgba.reserve(std::size_t{4} * kEdge * kEdge);
    std::vector<float> heights, rough;
    for (int y = 0; y < kEdge; ++y) {
        for (int x = 0; x < kEdge; ++x) {
            const Point point = point_at(x, y);
            heights.push_back(point.high);
            rough.push_back(point.rough);
            for (const float c : point.colour) {
                out.rgba.push_back(nearest_byte(std::clamp(c, 0.0F, 1.0F) * 255));
            }
            out.rgba.push_back(255);
        }
    }
    return {std::move(out), make_relief(kEdge, kEdge, heights, rough, kCoveringMetres)};
}
// How far a point is from the nearest edge of its field, in points.
int to_edge(int x, int y, int wide, int high) { return std::min({x % wide, wide - 1 - x % wide, y % high, high - 1 - y % high}); }
// A joint `deep` metres deep, and an edge that is round for so many points.
float raised(int from_edge, int joint, int round, float deep) {
    const float t = std::clamp(static_cast<float>(from_edge - joint + 1) / static_cast<float>(round), 0.0F, 1.0F);
    return deep * std::sqrt(1 - (1 - t) * (1 - t));
}

}  // namespace

Covering make_tiles() {
    constexpr int kTile = kEdge / 4;
    return covering([](int x, int y) {
        const int i = x / kTile, j = y / kTile;
        if (to_edge(x, y, kTile, kTile) < 2) {
            return Point{{0.33F, 0.32F, 0.31F}, 0, 1};
        }
        const float bright = 0.94F + 0.06F * chance(i, j, 1) + 0.07F * (spots(x, y, 16, 16, 2) - 0.5F) + 0.04F * (spots(x, y, 64, 64, 3) - 0.5F);
        const float worn = spots(x, y, 8, 8, 10);  // where many feet went it is dull
        return Point{times((i + j) % 2 == 0 ? Colour{0.80F, 0.77F, 0.71F} : Colour{0.40F, 0.44F, 0.47F}, bright), raised(to_edge(x, y, kTile, kTile), 2, 3, 0.003F), 0.35F + 0.45F * worn * worn};
    });
}
Covering make_bricks() {
    constexpr int kWide = kEdge / 8, kHigh = kEdge / 16;  // 25 by 12.5 cm
    return covering([](int x, int y) {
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
Covering make_planks() {
    constexpr int kHigh = kEdge / 8;
    return covering([](int x, int y) {
        const int plank = y / kHigh;
        if (y % kHigh < 2) {
            return Point{{0.20F, 0.13F, 0.07F}, 0};
        }
        const float grain = 0.6F * spots(x, y, 4, 128, 7) + 0.4F * spots(x, y, 16, 256, 8);  // long and thin, along the plank
        const int edge = std::min(y % kHigh, kHigh - 1 - y % kHigh);
        return Point{times({0.70F, 0.56F, 0.41F}, 0.72F + 0.2F * chance(plank, 0, 9) + 0.25F * grain), raised(edge, 2, 4, 0.005F) + 0.0022F * grain, 0.8F + 0.2F * grain};
    });
}

Covering make_timber() {
    // Knots, in parts of the picture: where, and how wide. The grain runs round them.
    constexpr std::array<std::array<float, 3>, 7> kKnots{{{0.11F, 0.18F, 0.010F}, {0.37F, 0.61F, 0.007F}, {0.52F, 0.09F, 0.006F}, {0.63F, 0.42F, 0.011F}, {0.78F, 0.86F, 0.008F}, {0.90F, 0.33F, 0.006F}, {0.24F, 0.90F, 0.007F}}};
    return covering([&](int x, int y) {
        const float u = (static_cast<float>(x) + 0.5F) / kEdge, v = (static_cast<float>(y) + 0.5F) / kEdge;
        float knot = 0, aside = 0;
        for (const auto& [at_u, at_v, wide] : kKnots) {
            const auto apart = [](float a, float b) { return a - b - std::round(a - b); };  // the shorter way, over the edge or not
            const float du = apart(u, at_u) / (wide * 2.2F), dv = apart(v, at_v) / wide, near = du * du * 0.4F + dv * dv;
            knot = std::max(knot, std::clamp(1.6F - 1.6F * (du * du + dv * dv), 0.0F, 1.0F));
            aside += dv * wide * 1.4F * std::exp(-near * 0.5F);
        }
        const int bent = ((y - static_cast<int>(std::lround(aside * kEdge))) % kEdge + kEdge) % kEdge;
        const float grain = 0.55F * spots(x, bent, 4, 128, 31) + 0.45F * spots(x, bent, 8, 256, 32), broad = spots(x, bent, 2, 24, 33);
        const float bright = (0.78F + 0.2F * grain + 0.14F * broad) * (1 - 0.5F * knot);
        return Point{times({0.86F, 0.67F, 0.46F}, bright), 0.0016F * grain - 0.0008F * knot, 0.85F + 0.15F * grain};
    });
}

// `joints`: whether it is laid in blocks.
Covering pale_stone(bool joints) {
    constexpr int kWide = kEdge / 2, kHigh = kEdge / 4;
    return covering([joints](int x, int y) {
        const int row = joints ? y / kHigh : 0, moved = joints ? (x + (row % 2) * kWide / 2) % kEdge : 0;
        const float soft = spots(x, y, 8, 8, 12) - 0.5F, grain = spots(x, y, 128, 128, 13) - 0.5F;
        const float bright = 0.9F + 0.08F * chance(moved / kWide, row, 14) + 0.12F * soft + 0.08F * grain;
        const int edge = joints ? to_edge(moved, y, kWide, kHigh) : kHigh;
        return Point{times({0.80F, 0.75F, 0.66F}, edge < 2 ? 0.7F : bright), raised(edge, 2, 4, 0.008F) + 0.002F * soft + 0.0012F * grain, 0.9F};
    });
}
Covering make_stones() { return pale_stone(true); }
Covering make_cut_stone() { return pale_stone(false); }
Covering make_level() {
    return covering([](int, int) { return Point{{1, 1, 1}}; });
}
// Plain weave: each thread goes over one and under the next. `checked`: every other band of threads is dyed, both ways.
Covering woven(bool checked) {
    constexpr int kThread = 4, kBand = kEdge / 8;  // points
    return covering([checked](int x, int y) {
        const int i = x / kThread, j = y / kThread;
        const bool upright = (i + j) % 2 == 0;  // the one that runs down lies on top here
        const auto bent = [](int at) { return std::sin((static_cast<float>(at % kThread) + 0.5F) * std::numbers::pi_v<float> / kThread); };
        const float over = 0.65F * (upright ? bent(x) : bent(y)) + 0.35F * (upright ? bent(y) : bent(x));
        const float thread = chance(upright ? i : j, upright ? 0 : 1, 21), uneven = spots(x, y, 16, 16, 22) - 0.5F;
        const bool dyed = checked && (upright ? x : y) / kBand % 2 == 0;
        const float bright = 0.80F + 0.14F * over + 0.06F * thread + 0.05F * uneven;
        return Point{times(dyed ? Colour{0.80F, 0.13F, 0.12F} : Colour{0.98F, 0.96F, 0.92F}, bright), 0.005F * over + 0.002F * thread, 1};
    });
}
Covering make_weave() { return woven(false); }
Covering make_checked() { return woven(true); }
Covering make_roof_tiles() {
    constexpr int kWide = kEdge / 8, kHigh = kEdge / 8;
    return covering([](int x, int y) {
        const int row = y / kHigh, moved = (x + (row % 2) * kWide / 2) % kEdge;
        const float down = static_cast<float>(y % kHigh) / kHigh, side = 2 * static_cast<float>(moved % kWide) / kWide - 1;
        const float bright = 0.75F + 0.3F * chance(moved / kWide, row, 15) + 0.15F * (spots(x, y, 64, 64, 16) - 0.5F);
        const bool gap = moved % kWide < 2 || y % kHigh < 2;  // the row above throws its shadow there
        return Point{times({0.36F, 0.33F, 0.35F}, gap ? 0.45F : bright), 0.018F * down + 0.006F * (1 - side * side) + 0.0008F * spots(x, y, 128, 128, 17), 0.75F};
    });
}
Covering make_plain() {
    return covering([](int x, int y) {
        const float soft = spots(x, y, 16, 16, 18) - 0.5F, grain = spots(x, y, 256, 256, 19) - 0.5F;
        const float bright = 0.97F + 0.04F * soft;
        return Point{{bright, bright, bright}, 0.0006F * grain + 0.0015F * soft, 0.92F + 0.16F * soft};
    });
}

Covering make_concrete() {
    constexpr int kPanel = kEdge / 2, kFromEdge = kEdge / 8, kHole = kEdge / 100;
    return covering([](int x, int y) {
        const float soft = spots(x, y, 6, 6, 20) - 0.5F, streaks = spots(x, y, 48, 3, 21) - 0.5F, grain = spots(x, y, 256, 256, 22) - 0.5F;
        const int edge = to_edge(x, y, kPanel, kPanel), across = std::min(x % kPanel, kPanel - 1 - x % kPanel) - kFromEdge, up = std::min(y % kPanel, kPanel - 1 - y % kPanel) - kFromEdge;
        const float from_hole = std::sqrt(static_cast<float>(across * across + up * up)) / kHole;
        const float bubble = std::max(spots(x, y, 128, 128, 23) - 0.86F, 0.0F) / 0.14F;
        const float bright = 0.72F + 0.05F * chance(x / kPanel, y / kPanel, 24) + 0.04F * soft + 0.04F * streaks + 0.04F * grain - 0.12F * bubble;
        const float shade = edge < 2 ? 0.75F : from_hole < 1 ? 0.6F : 1.0F, high = raised(edge, 2, 3, 0.005F) - (from_hole < 1 ? 0.006F : 0.0F);
        return Point{times({1, 1, 1}, bright * shade), high + 0.0015F * soft + 0.0006F * grain - 0.002F * bubble, 0.9F};
    });
}
Covering make_plaster() {
    return covering([](int x, int y) {
        const float soft = spots(x, y, 5, 5, 25) - 0.5F, strokes = spots(x, y, 14, 30, 26) - 0.5F, grain = spots(x, y, 200, 200, 27) - 0.5F;
        const float bright = 0.8F + 0.035F * soft + 0.03F * strokes + 0.05F * grain;
        return Point{times({1, 1, 1}, bright), 0.003F * soft + 0.0035F * strokes + 0.0016F * grain, 1};
    });
}

void add_as_pattern(Patterns& to, const Covering& covering) {
    const Image& from = covering.image;
    must_fit(from);
    if (covering.relief.width != from.width || covering.relief.height != from.height) {
        throw std::invalid_argument("a covering whose relief is not as large as its picture");
    }
    constexpr int kTimes = static_cast<int>(kPatternMetres / kCoveringMetres);
    static_assert(static_cast<float>(kTimes) * kCoveringMetres == kPatternMetres);
    // Only light and dark, not the colours: a wall keeps its own. Where a point is more than twice as bright as the average, as mortar is between
    // bricks, there is no room for it: then all of them come so much nearer to the average, or that would shift.
    std::vector<double> bright;
    bright.reserve(from.rgba.size() / 4);
    for (std::size_t i = 0; i < from.rgba.size(); i += 4) {
        bright.push_back(static_cast<double>(0.2126F * light_of(from.rgba[i]) + 0.7152F * light_of(from.rgba[i + 1]) + 0.0722F * light_of(from.rgba[i + 2])));
    }
    const double average = std::max(std::accumulate(bright.begin(), bright.end(), 0.0) / static_cast<double>(bright.size()), 1e-9);
    const double contrast = std::min(1.0, average / std::max(std::ranges::max(bright) - average, 1e-9));
    constexpr std::uint8_t kOfLarger = 50;  // see Painter::use_patterns()
    std::vector<std::uint8_t> shades;
    shades.reserve(from.rgba.size());
    for (const double one : bright) {
        const std::uint8_t shade = screen_of(static_cast<float>(std::clamp(0.5 + 0.5 * contrast * (one / average - 1), 0.0, 1.0)));
        shades.insert(shades.end(), {shade, shade, shade, kOfLarger});
    }
    const auto repeated = [&](const std::vector<std::uint8_t>& points) {
        std::vector<std::uint8_t> out;
        out.reserve(points.size() * kTimes * kTimes);
        const std::size_t row = std::size_t{4} * static_cast<std::size_t>(from.width);
        for (int y = 0; y < from.height * kTimes; ++y) {
            const auto begin = points.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(y % from.height) * row);
            for (int i = 0; i < kTimes; ++i) {
                out.insert(out.end(), begin, begin + static_cast<std::ptrdiff_t>(row));
            }
        }
        return out;
    };
    to.images.push_back({from.width * kTimes, from.height * kTimes, repeated(shades)});
    to.reliefs.push_back({from.width * kTimes, from.height * kTimes, repeated(covering.relief.points)});
}
void add_level(Patterns& to, Image image) {
    must_fit(image);
    Relief level{image.width, image.height, {}};
    level.points.reserve(image.rgba.size());
    for (std::size_t i = 0; i < image.rgba.size() / 4; ++i) {
        level.points.insert(level.points.end(), {128, 128, 0, 255});
    }
    to.images.push_back(std::move(image));
    to.reliefs.push_back(std::move(level));
}

}  // namespace engine

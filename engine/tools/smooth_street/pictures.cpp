#include "engine/tools/smooth_street/pictures.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "engine/view/noise.hpp"

namespace street {

using engine::chance;

namespace {

using Colour = std::array<float, 3>;  // of a screen, 0 to 1
Colour times(Colour c, float by) { return {c[0] * by, c[1] * by, c[2] * by}; }
Colour mixed(Colour a, Colour b, float t) { return {std::lerp(a[0], b[0], t), std::lerp(a[1], b[1], t), std::lerp(a[2], b[2], t)}; }

struct Dot {
    Colour colour;
    float high = 0;   // metres
    float rough = 1;  // as a part of what the material says
    float there = 1;
};
constexpr int kEdge = 1024;

template <typename DotAt>
engine::Covering covering(Cover cover, DotAt dot_at) {
    engine::Image out{kEdge, kEdge, {}};
    out.rgba.reserve(std::size_t{4} * kEdge * kEdge);
    std::vector<float> heights, rough;
    for (int y = 0; y < kEdge; ++y) {
        for (int x = 0; x < kEdge; ++x) {
            const Dot dot = dot_at((static_cast<float>(x) + 0.5F) / kEdge, (static_cast<float>(y) + 0.5F) / kEdge);
            heights.push_back(dot.high), rough.push_back(std::clamp(dot.rough, 0.0F, 1.0F));
            for (const float c : {dot.colour[0], dot.colour[1], dot.colour[2], dot.there}) {
                out.rgba.push_back(static_cast<std::uint8_t>(std::lround(std::clamp(c, 0.0F, 1.0F) * 255)));
            }
        }
    }
    return {std::move(out), engine::make_relief(kEdge, kEdge, heights, rough, metres_of(cover))};
}

struct Cell {       // of a wall laid in rows
    int across, row;
    float in;       // how far from its nearest edge, in metres
};
// `wide` and `high` in parts of the picture, which they have to divide; every row is moved by half a piece.
Cell laid(float u, float v, int across, int rows, float metres, float moved = 0.5F) {
    const float y = v * static_cast<float>(rows);
    const int row = static_cast<int>(y);
    float x = u * static_cast<float>(across) + (row % 2 == 1 ? moved : 0.0F);
    x -= x >= static_cast<float>(across) ? static_cast<float>(across) : 0;
    const float a = x - std::floor(x), b = y - std::floor(y);
    return {static_cast<int>(x), row, std::min(std::min(a, 1 - a) * metres / static_cast<float>(across), std::min(b, 1 - b) * metres / static_cast<float>(rows))};
}
float raised(float in, float joint, float round, float deep) {
    const float t = std::clamp((in - joint) / round, 0.0F, 1.0F);
    return deep * std::sqrt(1 - (1 - t) * (1 - t));
}
float line(float away, float half) { return std::clamp(1.5F - away / half, 0.0F, 1.0F); }

Dot grainy(float u, float v) {
    const float soft = spots(u, v, 6, 6, 1) - 0.5F, grain = spots(u, v, 340, 340, 2) - 0.5F;
    const float bright = 0.93F + 0.05F * soft + 0.05F * grain;
    return {{bright, bright, bright}, 0.0015F * soft + 0.0009F * grain, 0.95F};
}
Dot courses(float u, float v) {
    constexpr int kRows = 8;
    const float y = v * kRows, in = std::min(y - std::floor(y), std::ceil(y) - y) / kRows * metres_of(Cover::courses);
    Dot out = grainy(u, v);
    const float drips = spots(u, v, 90, 4, 3) - 0.5F;  // below each groove the rain leaves dark streaks
    out.colour = times(out.colour, (in < 0.012F ? 0.72F : 1.0F) * (1 + 0.04F * drips));
    out.high += raised(in, 0.01F, 0.02F, 0.018F);
    return out;
}
Dot bricks(float u, float v) {
    const Cell c = laid(u, v, 10, 28, metres_of(Cover::bricks));
    const float grain = spots(u, v, 400, 400, 4) - 0.5F;
    if (c.in < 0.005F) {
        return {times({0.74F, 0.70F, 0.66F}, 1 + 0.1F * grain), 0, 1};
    }
    const float bright = 0.86F + 0.2F * chance(c.across, c.row, 5) + 0.1F * grain;
    return {times({1, 0.97F + 0.05F * chance(c.across, c.row, 6), 0.96F}, bright), raised(c.in, 0.004F, 0.006F, 0.006F) + 0.0008F * grain, 0.92F};
}
Dot blocks(float u, float v) {
    // Rows of two heights, and each row with its own pieces.
    constexpr int kPairs = 5;
    const float y = v * kPairs, inside = y - std::floor(y);
    const bool low = inside < 0.4F;
    const int row = static_cast<int>(y) * 2 + (low ? 0 : 1), across = low ? 5 : 4;
    const float from = low ? 0 : 0.4F, high = low ? 0.4F : 0.6F, b = (inside - from) / high;
    float x = (u + chance(row, 0, 7)) * static_cast<float>(across);
    x = std::fmod(x, static_cast<float>(across));
    const float a = x - std::floor(x), metres = metres_of(Cover::blocks);
    const float in = std::min(std::min(a, 1 - a) * metres / static_cast<float>(across), std::min(b, 1 - b) * high * metres / kPairs);
    const int column = static_cast<int>(x);
    const float grain = spots(u, v, 300, 300, 8) - 0.5F, soft = spots(u, v, 12, 12, 9) - 0.5F, veins = spots(u, v, 10, 80, 10) - 0.5F;
    const float shade = chance(column, row, 11), warm = chance(column, row, 12);
    const Colour own = mixed({0.97F, 0.95F, 0.92F}, {1.0F, 0.95F, 0.88F}, warm);
    const float bright = (0.86F + 0.12F * shade + 0.08F * soft + 0.06F * grain + 0.06F * veins) * (in < 0.006F ? 0.78F : 1.0F);
    return {times(own, bright), raised(in, 0.004F, 0.012F, 0.009F) + 0.0025F * soft + 0.0015F * grain, 0.95F};
}
Dot rubble(float u, float v) {
    const Cell c = laid(u, v, 5, 10, metres_of(Cover::rubble));
    const float lumps = spots(u, v, 30, 40, 13) - 0.5F, grain = spots(u, v, 260, 260, 14) - 0.5F;
    const float bright = (0.7F + 0.3F * chance(c.across, c.row, 15) + 0.25F * lumps + 0.15F * grain) * (c.in < 0.01F ? 0.55F : 1.0F);
    return {times({1, 0.99F, 0.97F}, bright), raised(c.in, 0.008F, 0.05F, 0.03F) + 0.02F * lumps + 0.003F * grain, 0.95F};
}
Dot slabs(float u, float v) {
    // Sawn bluestone, 1 m by 50 cm: basalt, so there are small holes in it, and some slabs have a cloud of rust.
    const Cell c = laid(u, v, 4, 8, metres_of(Cover::slabs), 0.37F);
    const float grain = spots(u, v, 500, 500, 16) - 0.5F, soft = spots(u, v, 9, 9, 17) - 0.5F, holes = spots(u, v, 260, 260, 18);
    const float shade = chance(c.across, c.row, 19), spots_of_gum = spots(u, v, 120, 120, 20) > 0.965F ? 0.1F : 0.0F;
    const float bright = (0.82F + 0.17F * shade + 0.08F * soft + 0.07F * grain - (holes > 0.88F ? 0.12F : 0.0F) - spots_of_gum) * (c.in < 0.004F ? 0.5F : 1.0F);
    return {times({0.97F, 0.985F, 1.0F}, bright), raised(c.in, 0.003F, 0.004F, 0.004F) + 0.0006F * grain - (holes > 0.88F ? 0.001F : 0.0F), 0.8F + 0.15F * shade + 0.1F * grain};
}
Dot setts(float u, float v) {
    // The Kimberley sandstone of Federation Square: red, purple, cream and grey.
    constexpr std::array<Colour, 5> kColours{{{0.74F, 0.57F, 0.50F}, {0.68F, 0.54F, 0.52F}, {0.86F, 0.75F, 0.65F}, {0.62F, 0.55F, 0.55F}, {0.80F, 0.67F, 0.57F}}};
    const Cell c = laid(u, v, 22, 40, metres_of(Cover::setts), 0.5F);
    const float grain = spots(u, v, 300, 300, 21) - 0.5F;
    const Colour own = kColours[static_cast<std::size_t>(chance(c.across, c.row, 22) * 4.999F)];
    const float bright = (0.85F + 0.25F * chance(c.across, c.row, 23) + 0.12F * grain) * (c.in < 0.006F ? 0.5F : 1.0F);
    return {times(own, bright), raised(c.in, 0.004F, 0.012F, 0.008F) + 0.001F * grain, 0.95F};
}
Dot asphalt(float u, float v) {
    const float stones = spots(u, v, 430, 430, 24), fine = spots(u, v, 500, 500, 25) - 0.5F, soft = spots(u, v, 5, 5, 26) - 0.5F, broad = spots(u, v, 14, 14, 27) - 0.5F;
    const float bright = 0.80F + 0.13F * (stones - 0.5F) + 0.1F * fine + 0.10F * soft + 0.07F * broad + (stones > 0.9F ? 0.10F : 0.0F);
    return {{bright, bright, bright}, 0.0022F * stones + 0.001F * fine, 0.88F + 0.1F * soft};
}
Dot bed(float u, float v) {
    Dot out = grainy(u, v);
    const float bent = spots(u, v, 7, 7, 28) * 0.10F + spots(u, v, 24, 24, 29) * 0.03F;
    const float crack = line(std::abs(std::fmod(u * 2 + bent * 4 + 0.3F, 1.0F) - 0.5F) * 4, 0.004F) * (spots(u, v, 3, 3, 30) > 0.55F ? 1.0F : 0.0F);
    const float seam = line(std::min(u, 1 - u) * 8, 0.01F), oil = spots(u, v, 4, 9, 31), stones = spots(u, v, 300, 300, 32) - 0.5F;
    out.colour = times({1, 0.985F, 0.955F}, (0.86F + 0.13F * (oil - 0.5F) + 0.1F * stones) * (1 - 0.45F * std::max(crack, seam)));
    out.high += 0.0012F * stones - 0.004F * std::max(crack, seam);
    return out;
}
Dot slates(float u, float v) {
    const Cell c = laid(u, v, 12, 20, metres_of(Cover::slates));
    const float y = v * 20, down = y - std::floor(y), grain = spots(u, v, 200, 200, 33) - 0.5F, moss = spots(u, v, 9, 9, 34);
    const float bright = (0.72F + 0.3F * chance(c.across, c.row, 35) + 0.14F * grain) * (c.in < 0.004F ? 0.55F : 1.0F);
    return {times(mixed({0.96F, 0.97F, 1.0F}, {1.0F, 0.93F, 0.76F}, moss * moss), bright), 0.012F * down + 0.001F * grain, 0.9F};
}
Dot seams(float u, float v) {
    constexpr int kSheets = 4;
    const float x = u * kSheets, in = std::min(x - std::floor(x), std::ceil(x) - x) / kSheets * metres_of(Cover::seams);
    const float streaks = 0.5F * spots(u, v, 64, 7, 36) + 0.3F * spots(u, v, 29, 5, 35) + 0.2F * spots(u, v, 150, 40, 34), soft = spots(u, v, 7, 5, 37), grain = spots(u, v, 200, 200, 38) - 0.5F;
    const float worn = std::clamp(1.7F * streaks + 1.1F * soft - 0.85F - 0.5F * std::clamp(1 - in / 0.12F, 0.0F, 1.0F), 0.0F, 1.0F);
    const Colour own = mixed({0.54F, 0.59F, 0.52F}, {0.45F, 0.39F, 0.34F}, worn);  // green beside the seams, and brown between them
    return {times(own, 0.9F + 0.12F * grain + 0.1F * (soft - 0.5F)), 0.028F * std::clamp(1.6F - in / 0.016F, 0.0F, 1.0F) + 0.001F * soft, 0.85F + 0.1F * worn};
}
Dot sheets(float u, float v) {
    const Cell c = laid(u, v, 2, 10, metres_of(Cover::sheets), 0.31F);
    const float grain = spots(u, v, 20, 400, 39) - 0.5F, soft = spots(u, v, 6, 6, 40) - 0.5F;
    const float bright = (0.84F + 0.16F * chance(c.across, c.row, 41) + 0.05F * grain + 0.06F * soft) * (c.in < 0.006F ? 0.45F : 1.0F);
    return {times({0.98F, 0.99F, 1.0F}, bright), raised(c.in, 0.004F, 0.004F, 0.004F), 0.85F + 0.3F * (chance(c.across, c.row, 42) - 0.5F)};
}
Dot gravel(float u, float v) {
    const float a = spots(u, v, 90, 90, 43), b = spots(u, v, 210, 210, 44), soft = spots(u, v, 5, 5, 45) - 0.5F;
    const float bright = 0.45F + 0.45F * a * b + 0.3F * (b - 0.3F) + 0.1F * soft;
    return {times({1, 0.95F, 0.88F}, bright), 0.03F * a + 0.01F * b, 1};
}
Dot grass(float u, float v) {
    const float blades = spots(u, v, 420, 120, 46), other = spots(u, v, 130, 400, 47), soft = spots(u, v, 6, 6, 48), dry = spots(u, v, 17, 17, 49);
    return {times(mixed({0.72F, 0.95F, 0.50F}, {1.0F, 0.95F, 0.60F}, 0.5F * dry), 0.55F + 0.3F * blades + 0.2F * other + 0.1F * soft), 0.012F * blades + 0.01F * other, 1};
}
Dot bark(float u, float v) {
    // A plane tree's: it falls off in flat pieces, and what is under it is pale.
    const float a = spots(u, v, 7, 5, 50), b = spots(u, v, 16, 11, 51), grain = spots(u, v, 120, 60, 52) - 0.5F;
    const float pale = std::clamp((0.6F * a + 0.4F * b - 0.47F) * 14, 0.0F, 1.0F);
    return {times(mixed({0.62F, 0.57F, 0.47F}, {0.93F, 0.90F, 0.74F}, pale), 0.95F + 0.15F * grain), 0.006F * (1 - pale) + 0.001F * grain, 1};
}
Dot foliage(float u, float v) {
    // Broad leaves with five points, lying over each other. Each is asked for in the nine fields round a point.
    constexpr int kFields = 9;
    Dot out{{0.45F, 0.58F, 0.28F}, 0, 1, 0};
    float top = -1;
    const float x = u * kFields, y = v * kFields;
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            for (int more = 0; more < 2; ++more) {
                const int cx = static_cast<int>(std::floor(x)) + i, cy = static_cast<int>(std::floor(y)) + j, kx = (cx + kFields) % kFields, ky = (cy + kFields) % kFields;
                const auto kind = static_cast<std::uint32_t>(53 + more * 10);
                const float dx = x - (static_cast<float>(cx) + chance(kx, ky, kind)), dy = y - (static_cast<float>(cy) + chance(kx, ky, kind + 1));
                const float away = std::hypot(dx, dy), angle = std::atan2(dy, dx) + chance(kx, ky, kind + 2) * 6.28F;
                const float reach = (0.50F + 0.12F * std::cos(5 * angle) + 0.05F * std::cos(15 * angle)) * (0.75F + 0.35F * chance(kx, ky, kind + 3));
                const float order = chance(kx, ky, kind + 4);
                if (away < reach && order > top) {
                    top = order;
                    const float vein = std::abs(std::sin(2.5F * angle)) < 0.06F ? 1.12F : 1.0F;
                    out = {times(mixed({0.50F, 0.64F, 0.28F}, {0.74F, 0.80F, 0.38F}, chance(kx, ky, kind + 5)), (0.75F + 0.25F * order + 0.1F * away) * vein), 0.01F * order + 0.01F * (reach - away), 0.8F, 1};
                }
            }
        }
    }
    return out;
}
Dot streaks(float u, float v) {
    // Each narrow strip has dirt of its own, which ends sooner or later; near the top they all run together.
    const float fine = spots(u, v * 0.05F, 90, 2, 84), wide = spots(u, v * 0.1F, 22, 2, 85), cloud = spots(u, v, 7, 3, 86), grain = spots(u, v, 130, 130, 87);
    const float ends = 0.15F + 0.85F * (0.6F * wide + 0.4F * fine), down = std::clamp(1 - v / std::max(ends, 0.05F), 0.0F, 1.0F);
    const float there = down * down * (0.30F + 0.75F * fine * wide * 2) * (0.6F + 0.6F * cloud) * (0.8F + 0.4F * grain);
    return {{0.13F + 0.05F * cloud, 0.115F + 0.045F * cloud, 0.095F + 0.035F * cloud}, 0, 1, std::clamp(there * 1.35F, 0.0F, 0.85F) * std::min(1.0F, v * 60)};
}
Dot curtain(float u, float v) {
    constexpr int kPanes = 4, kStoreys = 2;
    const float x = u * kPanes, y = v * kStoreys * 2;
    const int column = static_cast<int>(x), row = static_cast<int>(y);
    const float metres = metres_of(Cover::curtain);
    const float in = std::min(std::min(x - std::floor(x), std::ceil(x) - x) * metres / kPanes, std::min(y - std::floor(y), std::ceil(y) - y) * metres / kStoreys / 2);
    if (in < 0.035F) {
        return {{0.62F, 0.64F, 0.66F}, 0.04F, 1};
    }
    const float shade = chance(column, row, 70), band = row % 2 == 0 ? 1.0F : 0.82F;
    return {times({1, 1, 1}, (0.82F + 0.18F * shade) * band), 0.002F * (shade - 0.5F) * u, 0.12F};
}
Dot flags(float u, float v) {
    const Cell c = laid(u, v, 5, 5, metres_of(Cover::flags), 0);
    Dot out = grainy(u, v);
    out.colour = times(out.colour, (0.9F + 0.12F * chance(c.across, c.row, 71)) * (c.in < 0.005F ? 0.6F : 1.0F));
    out.high += raised(c.in, 0.004F, 0.005F, 0.004F);
    return out;
}
Dot tiles(float u, float v) {
    const Cell c = laid(u, v, 10, 20, metres_of(Cover::tiles));
    const float bright = (0.82F + 0.24F * chance(c.across, c.row, 72)) * (c.in < 0.003F ? 0.5F : 1.0F);
    return {{bright, bright, bright}, raised(c.in, 0.002F, 0.006F, 0.003F), c.in < 0.003F ? 1.0F : 0.55F};
}
Dot stained(float u, float v) {
    // Panes of rippled green glass in lead, with red and yellow flowers in some.
    constexpr int kPanes = 4;
    const float x = u * kPanes, y = v * kPanes, a = x - std::floor(x) - 0.5F, b = y - std::floor(y) - 0.5F, away = std::hypot(a, b), ripples = spots(u, v, 90, 90, 73);
    const float lead = std::max(line(0.5F - std::max(std::abs(a), std::abs(b)), 0.02F), line(std::abs(away - 0.33F), 0.014F));
    const bool flower = away < 0.14F, ring = away < 0.33F;
    const Colour glass = flower ? Colour{0.95F, 0.72F, 0.30F} : ring ? Colour{0.55F, 0.74F, 0.48F} : Colour{0.62F, 0.70F, 0.58F};
    return {times(mixed(glass, {0.1F, 0.11F, 0.1F}, lead), 0.75F + 0.35F * ripples), 0.003F * ripples + 0.004F * lead, 0.5F + lead};
}
Dot dial(float u, float v) {
    const float a = (u - 0.5F) * 2, b = (v - 0.5F) * 2, away = std::hypot(a, b), angle = std::atan2(a, -b) / (2 * std::numbers::pi_v<float>);
    constexpr Colour kBlack{0.05F, 0.05F, 0.06F}, kWhite{0.94F, 0.93F, 0.88F};
    const auto near = [&](int times, float half, float from, float to) {  // strokes round the edge
        const float t = angle * static_cast<float>(times);
        const float aside = std::abs(t - std::round(t)) / static_cast<float>(times) * 2 * std::numbers::pi_v<float> * away;
        return away > from && away < to && aside < half;
    };
    const bool dark = away > 0.93F || near(12, 0.035F, 0.62F, 0.82F) || near(60, 0.008F, 0.84F, 0.89F) || std::abs(away - 0.90F) < 0.008F || std::abs(away - 0.60F) < 0.008F;
    return {dark ? kBlack : kWhite, 0, 0.6F};
}
Dot boards(float u, float v) {
    // A black letter or two would be too small to read from the street: lines of writing, and the number of the platform.
    constexpr Colour kYellow{0.95F, 0.82F, 0.30F}, kInk{0.13F, 0.12F, 0.08F};
    const float edge = std::min({u, 1 - u, v, 1 - v});
    const auto writing = [&](float from, float to, float left, float right, std::uint32_t kind) {
        const float x = u * 30;
        return v > from && v < to && u > left && u < right && std::fmod(x, 1.0F) < 0.68F && chance(static_cast<int>(x), static_cast<int>(v * 40), kind) > 0.3F;
    };
    const bool ink = writing(0.14F, 0.30F, 0.08F, 0.8F, 74) || writing(0.36F, 0.52F, 0.08F, 0.35F, 75) || writing(0.64F, 0.76F, 0.08F, 0.45F, 76), board = u > 0.72F && u < 0.92F && v > 0.58F && v < 0.84F;
    return {edge < 0.02F || board ? kInk : ink ? times(kYellow, 0.3F) : kYellow, 0, 0.7F};
}

}  // namespace

float spots(float u, float v, int across, int down, std::uint32_t kind) {
    const float x = u * static_cast<float>(across), y = v * static_cast<float>(down);
    const int i = static_cast<int>(std::floor(x)), j = static_cast<int>(std::floor(y));
    const auto soft = [](float t) { return t * t * (3 - 2 * t); };
    const float a = soft(x - static_cast<float>(i)), b = soft(y - static_cast<float>(j));
    const auto at = [&](int dx, int dy) { return chance((i + dx) % across, (j + dy) % down, kind); };
    return std::lerp(std::lerp(at(0, 0), at(1, 0), a), std::lerp(at(0, 1), at(1, 1), a), b);
}

float metres_of(Cover cover) {
    switch (cover) {
        case Cover::courses: return 3.36F;
        case Cover::bricks:
        case Cover::seams: return 2.4F;
        case Cover::blocks: return 3.5F;
        case Cover::rubble:
        case Cover::slabs:
        case Cover::setts:
        case Cover::asphalt:
        case Cover::slates: return 4;
        case Cover::bed: return 6;
        case Cover::sheets: return 4.8F;
        case Cover::gravel:
        case Cover::grass: return 3;
        case Cover::bark:
        case Cover::tiles: return 1.5F;
        case Cover::foliage: return 1.15F;
        case Cover::curtain: return 7.2F;
        case Cover::stained: return 3.2F;
        case Cover::dial:
        case Cover::boards:
        case Cover::streaks:
        case Cover::rooms:
        case Cover::shops: return 1;
        case Cover::offices: return 24;
        case Cover::facade: return 26;
        default: return 2;
    }
}

engine::Covering make(Cover cover) {
    switch (cover) {
        case Cover::grainy: return covering(cover, grainy);
        case Cover::courses: return covering(cover, courses);
        case Cover::bricks: return covering(cover, bricks);
        case Cover::blocks: return covering(cover, blocks);
        case Cover::rubble: return covering(cover, rubble);
        case Cover::slabs: return covering(cover, slabs);
        case Cover::setts: return covering(cover, setts);
        case Cover::asphalt: return covering(cover, asphalt);
        case Cover::bed: return covering(cover, bed);
        case Cover::slates: return covering(cover, slates);
        case Cover::seams: return covering(cover, seams);
        case Cover::sheets: return covering(cover, sheets);
        case Cover::gravel: return covering(cover, gravel);
        case Cover::grass: return covering(cover, grass);
        case Cover::bark: return covering(cover, bark);
        case Cover::streaks: return covering(cover, streaks);
        case Cover::foliage: return covering(cover, foliage);
        case Cover::curtain: return covering(cover, curtain);
        case Cover::flags: return covering(cover, flags);
        case Cover::tiles: return covering(cover, tiles);
        case Cover::stained: return covering(cover, stained);
        case Cover::dial: return covering(cover, dial);
        case Cover::boards: return covering(cover, boards);
        default:
            return covering(cover, [](float u, float v) {
                const float soft = spots(u, v, 12, 12, 80) - 0.5F, bright = 0.97F + 0.04F * soft;
                return Dot{{bright, bright, bright}, 0.0006F * soft, 0.95F + 0.1F * soft};
            });
    }
}

}  // namespace street

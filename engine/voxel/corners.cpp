#include "engine/voxel/corners.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace engine {

void ShadingCells::set_row(int y, int z, std::uint64_t row) {
    const std::size_t first = static_cast<std::size_t>(y - low_) * kLayer * 32 + static_cast<std::size_t>((z + 1) * kEdge);
    // 34 bits reach into two words, or three.
    for (std::size_t bit = first, left = kEdge; left > 0;) {
        const std::size_t now = std::min(left, 32 - bit % 32);
        const auto mask = static_cast<std::uint32_t>(((std::uint64_t{1} << now) - 1) << bit % 32);
        std::uint32_t& word = words_[bit / 32];
        word = (word & ~mask) | (static_cast<std::uint32_t>(row << bit % 32) & mask);
        row >>= now;
        bit += now;
        left -= now;
    }
}

namespace {

// From `a` where `part` is 0 to `b` where it is 1, by the curve of a wall's shade: see corners.glsl.
float fade(float a, float b, float part) {
    const float d = a > b ? part : 1 - part;
    return std::min(a, b) + std::abs(a - b) * (1 - std::numbers::sqrt2_v<float> * d / std::sqrt(1 + d * d));
}

}  // namespace

float open_to_sky(const ShadingCells& cells, Side side, Vec3 at) {
    constexpr float kKeptByEach = 0.25F;  // see corners.glsl
    constexpr float kNear = 0.25F;  // what stands on a face so near the end of its cell is in the next cell
    const std::array<float, 3> place{at.x, at.y, at.z};
    const auto out = static_cast<std::size_t>(axis_of(side)), u = static_cast<std::size_t>(u_axis_of(side)), v = static_cast<std::size_t>(v_axis_of(side));
    std::array<int, 3> front{};
    front[out] = static_cast<int>(std::floor(place[out] + (is_positive(side) ? kNear : -kNear)));
    front[u] = std::clamp(static_cast<int>(std::floor(place[u])), 0, kSectionEdge - 1);
    front[v] = std::clamp(static_cast<int>(std::floor(place[v])), 0, kSectionEdge - 1);
    const auto filled = [&](int along_u, int along_v) {
        std::array<int, 3> cell = front;
        cell[u] += along_u;
        cell[v] += along_v;
        return cells.at({cell[0], cell[1], cell[2]});
    };
    const auto shade = [&](int along_u, int along_v) { return static_cast<float>(corner_shade(filled(along_u, 0), filled(0, along_v), filled(along_u, along_v))); };
    const float part_u = std::clamp(place[u] - static_cast<float>(front[u]), 0.0F, 1.0F), part_v = std::clamp(place[v] - static_cast<float>(front[v]), 0.0F, 1.0F);
    return 1 - kKeptByEach * fade(fade(shade(-1, -1), shade(1, -1), part_u), fade(shade(-1, 1), shade(1, 1), part_u), part_v);
}

Vec3 with_light_thrown_back(float open, Vec3 colour) {
    const auto part = [&](float back) {
        const float a = 2.0404F * back - 0.3324F, b = -4.7951F * back + 0.6417F, c = 2.7552F * back + 0.6903F;
        return std::min(1.0F, std::max(open, ((open * a + b) * open + c) * open));
    };
    return {part(colour.x), part(colour.y), part(colour.z)};
}

}  // namespace engine

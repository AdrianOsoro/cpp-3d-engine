#include "engine/tools/smooth_street/outside.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

namespace street {

namespace {

using engine::Vec3;

// A thing as one sees it from far away in one direction: how near the nearest of it is at each point.
class Depths {
public:
    Depths(Vec3 towards, Vec3 middle, float radius) : towards_(towards), right_(unit(cross({0, 1, 0.001F}, towards))), up_(cross(towards, right_)), middle_(middle), scale_(kEdge / (2 * radius)), nearest_(std::size_t{kEdge} * kEdge, -std::numeric_limits<float>::max()) {}

    Vec3 put(Vec3 at) const {  // in points to the right and up, and metres towards the eye
        const Vec3 off = at - middle_;
        return {dot(off, right_) * scale_ + kEdge / 2.0F, dot(off, up_) * scale_ + kEdge / 2.0F, dot(off, towards_)};
    }
    void draw(Vec3 a, Vec3 b, Vec3 c) {
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::abs(area) < 1e-6F) {
            return;
        }
        const auto first = [](float p, float q, float r) { return std::max(static_cast<int>(std::ceil(std::min({p, q, r}) - 0.5F)), 0); };
        const auto last = [](float p, float q, float r) { return std::min(static_cast<int>(std::floor(std::max({p, q, r}) - 0.5F)), kEdge - 1); };
        for (int y = first(a.y, b.y, c.y); y <= last(a.y, b.y, c.y); ++y) {
            for (int x = first(a.x, b.x, c.x); x <= last(a.x, b.x, c.x); ++x) {
                const float right = static_cast<float>(x) + 0.5F, up = static_cast<float>(y) + 0.5F;
                const float of_b = ((right - a.x) * (c.y - a.y) - (up - a.y) * (c.x - a.x)) / area, of_c = ((b.x - a.x) * (up - a.y) - (b.y - a.y) * (right - a.x)) / area;
                if (of_b >= 0 && of_c >= 0 && of_b + of_c <= 1) {
                    float& there = nearest_[index(x, y)];
                    there = std::max(there, a.z + of_b * (b.z - a.z) + of_c * (c.z - a.z));
                }
            }
        }
    }
    bool sees(Vec3 at, float slack) const { return at.z + slack >= nearest_[index(std::clamp(static_cast<int>(at.x), 0, kEdge - 1), std::clamp(static_cast<int>(at.y), 0, kEdge - 1))]; }

private:
    static constexpr int kEdge = 400;
    static std::size_t index(int x, int y) { return static_cast<std::size_t>(y) * kEdge + static_cast<std::size_t>(x); }
    Vec3 towards_, right_, up_, middle_;
    float scale_;
    std::vector<float> nearest_;
};

std::vector<Vec3> directions() {
    constexpr int kRound = 12;
    std::vector<Vec3> out{{0, 1, 0}};
    for (const float high : {0.03F, 0.5F, 1.0F}) {  // radians above the ground
        for (int i = 0; i < kRound; ++i) {
            const float turn = 2 * std::numbers::pi_v<float> * static_cast<float>(i) / kRound;
            out.push_back({std::cos(high) * std::sin(turn), std::sin(high), std::cos(high) * std::cos(turn)});
        }
    }
    return out;
}

}  // namespace

std::vector<std::vector<bool>> seen_from_outside(std::span<const engine::Shape* const> shapes, float slack) {
    Vec3 low{1e30F, 1e30F, 1e30F}, high = low * -1;
    std::vector<std::vector<bool>> out;
    for (const engine::Shape* const shape : shapes) {
        out.emplace_back(shape->corners.size(), false);
        for (const engine::ShapeCorner& corner : shape->corners) {
            const Vec3 at = corner.at;
            low = {std::min(low.x, at.x), std::min(low.y, at.y), std::min(low.z, at.z)}, high = {std::max(high.x, at.x), std::max(high.y, at.y), std::max(high.z, at.z)};
        }
    }
    std::vector<Vec3> put;
    for (const Vec3 towards : directions()) {
        Depths depths(towards, (low + high) * 0.5F, std::max(length(high - low) / 2, 1e-3F));
        for (const engine::Shape* const shape : shapes) {
            put.clear();
            std::ranges::transform(shape->corners, std::back_inserter(put), [&](const engine::ShapeCorner& corner) { return depths.put(corner.at); });
            for (std::size_t i = 0; i + 2 < shape->triangles.size(); i += 3) {
                depths.draw(put[shape->triangles[i]], put[shape->triangles[i + 1]], put[shape->triangles[i + 2]]);
            }
        }
        for (std::size_t i = 0; i < shapes.size(); ++i) {
            for (std::size_t k = 0; k < out[i].size(); ++k) {
                out[i][k] = out[i][k] || depths.sees(depths.put(shapes[i]->corners[k].at), slack);
            }
        }
    }
    return out;
}

std::vector<std::uint32_t> without_hidden(std::span<const std::uint32_t> triangles, const std::vector<bool>& seen) {
    std::vector<std::uint32_t> out;
    for (std::size_t i = 0; i + 2 < triangles.size(); i += 3) {
        if (seen[triangles[i]] || seen[triangles[i + 1]] || seen[triangles[i + 2]]) {
            out.insert(out.end(), {triangles[i], triangles[i + 1], triangles[i + 2]});
        }
    }
    return out;
}

}  // namespace street

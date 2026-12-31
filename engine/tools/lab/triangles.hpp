// A world of triangles for a scene without blocks: hills, roads, bridges, ramps. What is drawn is what the bodies touch.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/rigid/shapes/ground.hpp"
#include "engine/view/shape.hpp"

namespace lab {

// Each triangle belongs to a kind: grass, tar, whatever the scene calls them. A kind is one shape.
class Triangles {
public:
    using Height = std::function<float(float x, float z)>;
    static constexpr float kPicture = 2;  // metres: so wide is a picture on it

    explicit Triangles(std::size_t kinds) : shapes_(kinds) {}

    // Corners anticlockwise as seen from outside, each with the way it looks.
    void triangle(std::size_t kind, const std::array<engine::Vec3, 3>& corner, const std::array<engine::Vec3, 3>& normal) {
        engine::Shape& shape = shapes_[kind];
        for (std::size_t i = 0; i < 3; ++i) {
            const engine::Vec3 at = corner[i], n = normal[i];
            // The picture lies on the ground as seen from above, and upright on what is steep.
            const bool steep = std::abs(n.y) < 0.5F, facing_x = std::abs(n.x) > std::abs(n.z);
            const engine::Vec3 along = steep && facing_x ? engine::Vec3{0, 0, 1} : engine::Vec3{1, 0, 0};
            shape.triangles.push_back(static_cast<std::uint32_t>(shape.corners.size()));
            shape.corners.push_back({.at = at, .normal = n, .texture = {engine::dot(at, along) / kPicture, (steep ? -at.y : at.z) / kPicture}, .along = {along.x, along.y, along.z, -1}});
            triangles_.push_back(static_cast<std::uint32_t>(corners_.size()));
            corners_.push_back(at);
        }
    }
    void quad(std::size_t kind, engine::Vec3 a, engine::Vec3 b, engine::Vec3 c, engine::Vec3 d) {  // flat
        for (const std::array<engine::Vec3, 3>& one : {std::array{a, b, c}, std::array{a, c, d}}) {
            const engine::Vec3 flat = engine::unit(engine::cross(one[1] - one[0], one[2] - one[0]));
            triangle(kind, one, {flat, flat, flat});
        }
    }
    void box(std::size_t kind, engine::Vec3 low, engine::Vec3 high) {
        const auto at = [&](int x, int y, int z) { return engine::Vec3{x != 0 ? high.x : low.x, y != 0 ? high.y : low.y, z != 0 ? high.z : low.z}; };
        quad(kind, at(0, 1, 0), at(0, 1, 1), at(1, 1, 1), at(1, 1, 0));
        quad(kind, at(0, 0, 0), at(1, 0, 0), at(1, 0, 1), at(0, 0, 1));
        quad(kind, at(0, 0, 0), at(0, 0, 1), at(0, 1, 1), at(0, 1, 0));
        quad(kind, at(1, 0, 0), at(1, 1, 0), at(1, 1, 1), at(1, 0, 1));
        quad(kind, at(0, 0, 1), at(1, 0, 1), at(1, 1, 1), at(0, 1, 1));
        quad(kind, at(0, 0, 0), at(0, 1, 0), at(1, 1, 0), at(1, 0, 0));
    }
    // Hilly land round the middle, `wide` by `deep` metres in cells of `cell`. `kind_at` gets the middle of each.
    void land(float wide, float deep, float cell, const Height& height, const std::function<std::size_t(float x, float z)>& kind_at) {
        const auto at = [&](float x, float z) { return engine::Vec3{x, height(x, z), z}; };
        for (int column = 0; column < static_cast<int>(wide / cell); ++column) {
            for (int row = 0; row < static_cast<int>(deep / cell); ++row) {
                const float x = static_cast<float>(column) * cell - wide / 2, z = static_cast<float>(row) * cell - deep / 2;
                const engine::Vec3 a = at(x, z), b = at(x, z + cell), c = at(x + cell, z + cell), d = at(x + cell, z);
                const auto up = [&](engine::Vec3 p) { return up_at(height, p.x, p.z); };
                const std::size_t kind = kind_at(x + cell / 2, z + cell / 2);
                triangle(kind, {a, b, c}, {up(a), up(b), up(c)});
                triangle(kind, {a, c, d}, {up(a), up(c), up(d)});
            }
        }
    }
    static engine::Vec3 up_at(const Height& height, float x, float z) {
        constexpr float kStep = 0.05F;
        return engine::unit({height(x - kStep, z) - height(x + kStep, z), 2 * kStep, height(x, z - kStep) - height(x, z + kStep)});
    }

    const engine::Shape& shape(std::size_t kind) const { return shapes_[kind]; }
    std::shared_ptr<const engine::rigid::Ground> ground() const { return std::make_shared<const engine::rigid::Ground>(corners_, triangles_); }

private:
    std::vector<engine::Shape> shapes_;
    std::vector<engine::Vec3> corners_;
    std::vector<std::uint32_t> triangles_;
};

}  // namespace lab

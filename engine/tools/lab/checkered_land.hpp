// Land of any height for a scene without cells: one ground of triangles, seen as squares of two metres in two shades of green, for the eye to measure by.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "engine/app/game.hpp"
#include "engine/rigid/world/world.hpp"

namespace lab {

class CheckeredLand {
public:
    // `half` its size in metres; high(x, z) says how high it is.
    template <typename High>
    CheckeredLand(engine::Painter& painter, engine::rigid::World& world, float half, High&& high) : painter_(painter) {
        constexpr float kCell = 0.5F;  // metres, of its triangles
        constexpr int kSquare = 4;     // cells
        std::array<engine::Shape, 2> shapes;
        std::vector<engine::Vec3> corners;
        std::vector<std::uint32_t> triangles;
        const int cells = static_cast<int>(2 * half / kCell);
        for (int z = 0; z < cells; ++z) {
            for (int x = 0; x < cells; ++x) {
                engine::Shape& shape = shapes[static_cast<std::size_t>((x / kSquare + z / kSquare) % 2)];
                const auto at = [&](int right, int down) {
                    const float to_x = static_cast<float>(x + right) * kCell - half, to_z = static_cast<float>(z + down) * kCell - half;
                    return engine::Vec3{to_x, high(to_x, to_z), to_z};
                };
                for (const std::array<engine::Vec3, 3>& three : {std::array{at(0, 0), at(0, 1), at(1, 1)}, std::array{at(0, 0), at(1, 1), at(1, 0)}}) {
                    const engine::Vec3 out = unit(cross(three[1] - three[0], three[2] - three[0]));
                    for (const engine::Vec3 corner : three) {
                        shape.triangles.push_back(static_cast<std::uint32_t>(shape.corners.size()));
                        triangles.push_back(static_cast<std::uint32_t>(corners.size()));
                        shape.corners.push_back({.at = corner, .normal = out});  // each triangle is flat, so that one sees over what they walk
                        corners.push_back(corner);
                    }
                }
            }
        }
        for (std::size_t shade = 0; shade < 2; ++shade) {
            shapes_[shade] = painter_.keep_shape(shapes[shade]);
        }
        engine::rigid::Setup ground;
        ground.ground = std::make_shared<const engine::rigid::Ground>(corners, triangles);
        world.add(ground);
    }
    ~CheckeredLand() {
        painter_.place_shapes({});
        for (const engine::ShapeHandle shape : shapes_) {
            painter_.forget_shape(shape);
        }
    }
    CheckeredLand(const CheckeredLand&) = delete;
    CheckeredLand& operator=(const CheckeredLand&) = delete;

    // For Bodies::end(). It holds until the next call.
    std::span<const engine::ShapeGroup> seen_from(const engine::Place& eye) {
        const engine::Placement at = placement(engine::Transform{}, eye);
        things_ = {{{at, {.red = 0.13F, .green = 0.21F, .blue = 0.09F}}, {at, {.red = 0.17F, .green = 0.26F, .blue = 0.12F}}}};
        for (std::size_t shade = 0; shade < 2; ++shade) {
            groups_[shade] = {.shape = shapes_[shade], .things = {&things_[shade], 1}, .who = {}};
        }
        return groups_;
    }

private:
    engine::Painter& painter_;
    std::array<engine::ShapeHandle, 2> shapes_{};
    std::array<engine::ShapeThing, 2> things_;
    std::array<engine::ShapeGroup, 2> groups_;
};

}  // namespace lab

// Land of triangles and blocks that never move, for tests of what walks or rolls over them.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "engine/rigid/world/world.hpp"

namespace rigid_land {

using namespace engine;
using namespace engine::rigid;

inline std::shared_ptr<const Ground> land(int cells, float edge, const std::function<float(float, float)>& high) {
    std::vector<Vec3> corners;
    std::vector<std::uint32_t> triangles;
    for (int z = 0; z <= cells; ++z) {
        for (int x = 0; x <= cells; ++x) {
            const float at_x = (static_cast<float>(x) - static_cast<float>(cells) / 2) * edge, at_z = (static_cast<float>(z) - static_cast<float>(cells) / 2) * edge;
            corners.push_back({at_x, high(at_x, at_z), at_z});
            if (x < cells && z < cells) {
                const auto a = static_cast<std::uint32_t>(z * (cells + 1) + x), b = a + static_cast<std::uint32_t>(cells) + 1;
                triangles.insert(triangles.end(), {a, b, b + 1, a, b + 1, a + 1});
            }
        }
    }
    return std::make_shared<const Ground>(corners, triangles);
}
inline void add_land(World& world, const std::function<float(float, float)>& high, int cells = 100, float edge = 0.6f) {
    Setup s;
    s.ground = land(cells, edge, high);
    world.add(s);
}
inline float flat(float, float) { return 0; }
inline void block(World& world, Vec3 low, Vec3 high) {
    Setup s;
    s.solid.half = (high - low) * 0.5f, s.where.at = Place{} + (low + high) * 0.5f, s.density = 0;
    world.add(s);
}

}  // namespace rigid_land

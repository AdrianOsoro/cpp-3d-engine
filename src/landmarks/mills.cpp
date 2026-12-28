#include "landmarks/mills.hpp"

#include <algorithm>
#include <cmath>
#include <format>

#include "landmarks/shapes.hpp"

void build_mill_wheels(World& world, const CityPlan& plan) {
    constexpr double radius = 4;
    for (const Mill& mill : plan.mills) {
        const int out = dx(mill.river);  // from the house into the stream
        const int cy = mill.water + 3;
        // Two rims side by side, joined by the paddles between them.
        for (int k = 2; k <= 3; ++k) {  // clear of the eaves
            const int x = mill.x + out * k;
            for (int b = -6; b <= 6; ++b) {
                for (int h = -6; h <= 6; ++h) {
                    const double r = std::hypot(b, h);
                    const double angle = std::atan2(h, b) / 0.7854;
                    const bool spoke = (b == 0 || h == 0) && r < radius;
                    const bool rim = std::abs(r - radius) < 0.72;
                    const bool paddle = r >= radius && r < radius + 1.6 && std::abs(angle - std::round(angle)) < 0.14;
                    if (!spoke && !rim && !paddle) {
                        continue;
                    }
                    const int y = cy + h, z = mill.z + b;
                    const BlockId there = world.get(x, y, z);
                    if (there != air && !world.state(there).contains("water")) {
                        continue;
                    }
                    world.set(x, y, z, world.id(paddle ? "spruce_planks" : spoke ? (b == 0 ? "stripped_spruce_log[axis=y]" : "stripped_spruce_log[axis=z]") : "dark_oak_planks"));
                }
            }
        }
        // The axle, from a post in the stream into the mill, where it turns the stones.
        for (int k = 4; k >= -mill.gap - 2; --k) {
            world.set(mill.x + out * k, cy, mill.z, world.id("stripped_oak_log[axis=x]"));
        }
        for (int y = cy; y > plan.ground(mill.x + out * 4, mill.z) - 1; --y) {
            if (y < cy) {
                world.set(mill.x + out * 4, y, mill.z, world.id("dark_oak_log[axis=y]"));
            }
        }
        if (cy > mill.y) {
            world.set(mill.x - out * (mill.gap + 3), cy, mill.z, world.id("grindstone[face=wall,facing=" + std::string(name_of(opposite(mill.river))) + "]"));
        }
        if (mill.deep == 0) {
            continue;
        }
        // Sacks of flour and grain by the wall.
        const int front = mill.x - out * mill.deep;
        for (int b = -1; b <= 1; ++b) {
            world.set_if_air(front, mill.y + 1, mill.z + 3 * (b == 0 ? -1 : b), world.id(b < 0 ? "white_wool" : "hay_block[axis=x]"));
        }
    }
}

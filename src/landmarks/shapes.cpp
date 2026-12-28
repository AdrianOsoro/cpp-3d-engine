#include "landmarks/shapes.hpp"

void wind_stair(World& world, const std::vector<std::pair<int, int>>& ring, int y, int top, std::string_view slab) {
    const BlockId low = world.id(std::string(slab) + "[type=bottom]");
    const BlockId high = world.id(std::string(slab) + "[type=top]");
    const int halves = 2 * (top - y);
    for (int i = 0; i < halves; ++i) {
        const auto [x, z] = ring[static_cast<std::size_t>(i) % ring.size()];
        const int at = y + 1 + i / 2;
        world.set(x, at, z, i % 2 == 0 ? low : high);
        for (int h = 1; h <= 3; ++h) {
            world.set(x, at + h, z, air);
        }
    }
}

void floor_round_stair(World& world, const std::vector<std::pair<int, int>>& ring, int y, int top, int level, BlockId block) {
    std::vector<bool> open(ring.size(), false);
    for (int i = 0; i < 2 * (top - y); ++i) {
        const int at = y + 1 + i / 2;
        if (level >= at && level <= at + 3) {
            open[static_cast<std::size_t>(i) % ring.size()] = true;
        }
    }
    for (std::size_t i = 0; i < ring.size(); ++i) {
        if (!open[i]) {
            world.set(ring[i].first, level, ring[i].second, block);
        }
    }
}

std::vector<std::pair<int, int>> rectangle_ring(int x0, int z0, int x1, int z1) {
    std::vector<std::pair<int, int>> ring;
    for (int x = x0; x < x1; ++x) {
        ring.emplace_back(x, z0);
    }
    for (int z = z0; z < z1; ++z) {
        ring.emplace_back(x1, z);
    }
    for (int x = x1; x > x0; --x) {
        ring.emplace_back(x, z1);
    }
    for (int z = z1; z > z0; --z) {
        ring.emplace_back(x0, z);
    }
    return ring;
}

void flight(World& world, int x, int y, int z, Dir up, int steps, int width, std::string_view family, const Mix& below) {
    const BlockId step = world.id(stairs(family, up));
    const Dir side = turn(up, 1);
    for (int i = 0; i < steps; ++i) {
        for (int w = 0; w < width; ++w) {
            const int cx = x + dx(up) * i + dx(side) * w;
            const int cz = z + dz(up) * i + dz(side) * w;
            world.set(cx, y + 1 + i, cz, step);
            for (int k = y + 1; k <= y + i; ++k) {
                world.set(cx, k, cz, below.at(cx, k, cz));
            }
            for (int h = 2; h <= 5; ++h) {
                world.set(cx, y + i + h, cz, air);
            }
        }
    }
}

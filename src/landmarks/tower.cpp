#include "landmarks/tower.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>
#include <vector>

TowerStyle stone_tower(World& world) {
    TowerStyle s;
    s.wall = world.mix({{"stone_bricks", 7}, {"cracked_stone_bricks", 1}, {"mossy_stone_bricks", 1}, {"andesite", 2}, {"stone", 1}});
    s.roof = world.mix({{"deepslate_tiles", 6}, {"cracked_deepslate_tiles", 1}, {"deepslate_bricks", 1}});
    s.roof_stairs = "deepslate_tile_stairs";
    s.banner = "red";
    return s;
}

void round_tower(World& world, int cx, int cz, int foot, int floor_y, int top, int radius, const TowerStyle& style,
                 bool pointed, Dir door) {
    const auto distance = [&](int x, int z) { return std::hypot(x - cx, z - cz); };
    const double outer = radius + 0.4;
    const double inner = radius - 0.75;
    for (int x = cx - radius - 2; x <= cx + radius + 2; ++x) {
        for (int z = cz - radius - 2; z <= cz + radius + 2; ++z) {
            const double d = distance(x, z);
            if (d > outer) {
                // A spreading foot, and a collar of brackets under the top.
                if (d < outer + 1) {
                    for (int y = foot; y <= floor_y + 2; ++y) {
                        world.set(x, y, z, style.wall.at(x, y, z));
                    }
                    const Dir in = std::abs(x - cx) > std::abs(z - cz) ? (x < cx ? Dir::east : Dir::west) : (z < cz ? Dir::south : Dir::north);
                    world.set(x, floor_y + 3, z, world.id(std::format("{}[facing={},half=bottom]", style.trim_stairs, name_of(in))));
                    world.set(x, top - 1, z, world.id(std::format("{}[facing={},half=top]", style.trim_stairs, name_of(in))));
                    world.set(x, top, z, style.wall.at(x, top, z));
                    if (!pointed) {
                        world.set(x, top + 1, z, style.wall.at(x, top + 1, z));
                        if ((x + z) % 2 == 0) {
                            world.set(x, top + 2, z, style.wall.at(x, top + 2, z));
                        }
                    }
                }
                continue;
            }
            for (int y = foot; y <= top; ++y) {
                const bool solid = d > inner || y <= floor_y || y == top;
                world.set(x, y, z, solid ? style.wall.at(x, y, z) : air);
            }
            for (int y = top + 1; y <= top + 4; ++y) {
                world.set(x, y, z, air);
            }
        }
    }

    // The stair: a ring of cells just inside the wall, each half a block higher than the last.
    std::vector<std::pair<int, int>> ring;
    const double walk = inner - 0.6;
    const double start = std::numbers::pi / 2 * (static_cast<int>(door) + 1);  // away from the door
    for (int i = 0; i < 720; ++i) {
        const double angle = start + i * std::numbers::pi / 360;
        const int x = cx + static_cast<int>(std::lround(std::cos(angle) * walk));
        const int z = cz + static_cast<int>(std::lround(std::sin(angle) * walk));
        if (!ring.empty() && ring.back() == std::pair{x, z}) {
            continue;
        }
        if (!ring.empty() && ring.back().first != x && ring.back().second != z) {
            const std::pair a{x, ring.back().second};
            const std::pair b{ring.back().first, z};
            ring.push_back(distance(a.first, a.second) < distance(b.first, b.second) ? a : b);
        }
        ring.emplace_back(x, z);
    }
    if (ring.size() > 1 && ring.front() == ring.back()) {
        ring.pop_back();
    }
    const BlockId low = world.id(style.step_slab + "[type=bottom]");
    const BlockId high = world.id(style.step_slab + "[type=top]");
    const BlockId floor = world.id(style.floor);
    const auto on_ring = [&](int x, int z) { return std::ranges::find(ring, std::pair{x, z}) != ring.end(); };
    for (int y = floor_y + 6; y + 4 < top; y += 6) {
        for (int x = cx - radius; x <= cx + radius; ++x) {
            for (int z = cz - radius; z <= cz + radius; ++z) {
                if (distance(x, z) <= inner && !on_ring(x, z)) {
                    world.set(x, y, z, floor);
                }
            }
        }
        world.set(cx, y - 1, cz, world.id("lantern[hanging=true]"));
        if (radius >= 5) {
            world.set(cx, y + 1, cz, world.id("barrel[facing=up]"));
        }
    }
    for (int half = 0; half < 2 * (top - floor_y); ++half) {
        const auto [x, z] = ring[static_cast<std::size_t>(half) % ring.size()];
        const int y = floor_y + 1 + half / 2;
        world.set(x, y, z, half % 2 == 0 ? low : high);
        for (int h = 1; h <= 3 && half > 2 * (top - floor_y) - 9; ++h) {
            if (y + h <= top + 2) {
                world.set(x, y + h, z, air);
            }
        }
    }

    // Slits looking out between the floors, and a way in.
    for (int y = floor_y + 8; y + 3 < top; y += 6) {
        for (const Dir d : all_dirs) {
            for (int out = radius - 1; out <= radius + 1; ++out) {
                const int x = cx + dx(d) * out;
                const int z = cz + dz(d) * out;
                if (distance(x, z) > inner && world.get(x, y, z) != air && distance(x, z) <= outer) {
                    world.set(x, y, z, world.id("iron_bars"));
                    world.set(x, y + 1, z, world.id("iron_bars"));
                }
            }
        }
    }
    for (int out = radius - 1; out <= radius + 2; ++out) {
        const int x = cx + dx(door) * out;
        const int z = cz + dz(door) * out;
        if (distance(x, z) > inner) {
            for (int y = floor_y + 1; y <= floor_y + 3; ++y) {
                world.set(x, y, z, air);
            }
        }
    }

    if (pointed) {
        const int height = radius * 3;
        for (int h = 0; h <= height; ++h) {
            const double r = (radius + 1.6) * std::pow(1 - static_cast<double>(h) / (height + 1), 0.85);
            for (int x = cx - radius - 2; x <= cx + radius + 2; ++x) {
                for (int z = cz - radius - 2; z <= cz + radius + 2; ++z) {
                    const double d = distance(x, z);
                    if (d <= r && (d > r - 1.5 || h == 0)) {
                        if (h == 0 && d < inner) {
                            continue;
                        }
                        if (d > r - 0.8 && !style.roof_stairs.empty() && h > 0) {
                            const Dir in = std::abs(x - cx) > std::abs(z - cz) ? (x < cx ? Dir::east : Dir::west) : (z < cz ? Dir::south : Dir::north);
                            world.set(x, top + 1 + h, z, world.id(std::format("{}[facing={},half=bottom]", style.roof_stairs, name_of(in))));
                        } else {
                            world.set(x, top + 1 + h, z, style.roof.at(x, top + h, z));
                        }
                    }
                }
            }
        }
        // The stair comes out under the cone; leave headroom there.
        world.set(cx, top + height + 2, cz, world.id(style.trim_wall));
        world.set(cx, top + height + 3, cz, world.id("waxed_lightning_rod[facing=up]"));
        world.set(cx, top + 4, cz, world.id("lantern[hanging=true]"));
    } else {
        world.set(cx, top + 1, cz, world.id(style.trim_wall));
        for (int h = 2; h <= 6; ++h) {
            world.set(cx, top + h, cz, world.id("spruce_fence"));
        }
        if (!style.banner.empty()) {
            for (int k = 1; k <= 3; ++k) {
                for (int h = 5; h <= 6; ++h) {
                    if (k < 3 || h == 6) {
                        world.set(cx + k, top + h, cz, world.id(style.banner + "_wool"));
                    }
                }
            }
        }
    }
}

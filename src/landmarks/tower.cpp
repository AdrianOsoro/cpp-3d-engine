#include "landmarks/tower.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <map>
#include <string_view>
#include <utility>
#include <vector>

TowerStyle stone_tower(World& world) {
    TowerStyle s;
    s.wall = world.mix({{"stone_bricks", 7}, {"cracked_stone_bricks", 1}, {"mossy_stone_bricks", 1}, {"andesite", 2}, {"stone", 1}});
    s.roof = world.mix({{"deepslate_tiles", 6}, {"cracked_deepslate_tiles", 1}, {"deepslate_bricks", 1}});
    s.roof_stairs = "deepslate_tile_stairs";
    s.banner = "red";
    return s;
}

namespace {

struct Step {
    std::size_t cell;  // position in the ring
    int halves;        // height of its surface above the ground floor, in half blocks
    int block(int floor_y) const { return floor_y + 1 + (halves - 1) / 2; }
};

// The cells just inside the wall as one closed loop, each touching the next, going round clockwise.
std::vector<std::pair<int, int>> stair_ring(int radius, double inner) {
    std::vector<std::pair<int, int>> cells;
    const auto within = [&](int x, int z) { return std::hypot(x, z) <= inner; };
    for (int x = -radius; x <= radius; ++x) {
        for (int z = -radius; z <= radius; ++z) {
            bool edge = false;
            for (int i = -1; i <= 1; ++i) {
                for (int k = -1; k <= 1; ++k) {
                    edge |= !within(x + i, z + k);
                }
            }
            if (within(x, z) && edge) {
                cells.emplace_back(x, z);
            }
        }
    }
    std::ranges::sort(cells, {}, [](const std::pair<int, int>& c) { return std::atan2(c.second, c.first); });
    return cells;
}

// Half a block up for each cell, with a level stretch here and there so the stair meets each door at its height.
std::vector<Step> plan_stair(std::size_t cells, std::size_t start, const std::vector<std::pair<std::size_t, int>>& stops, int top) {
    std::vector<Step> steps;
    std::size_t at = (start + cells - 1) % cells;
    int height = 0;
    for (const auto& [cell, wanted] : stops) {
        const int climb = wanted - height;
        int length = static_cast<int>((cell + cells - at) % cells);
        while (length < climb) {
            length += static_cast<int>(cells);
        }
        for (int i = 1; i <= length; ++i) {
            steps.push_back({(at + static_cast<std::size_t>(i)) % cells, height + i * climb / length});
        }
        at = cell;
        height = wanted;
    }
    while (height < top) {
        at = (at + 1) % cells;
        steps.push_back({at, ++height});
    }
    // A level stretch at the very start is just the floor.
    std::erase_if(steps, [](const Step& s) { return s.halves == 0; });
    return steps;
}

// What the people who use a tower leave on its floors.
void furnish_floor(World& world, int cx, int y, int cz, int number, bool roomy) {
    const auto put = [&](int a, int h, int b, std::string_view what) { world.set_if_air(cx + a, y + h, cz + b, world.id(what)); };
    if (!roomy) {
        put(0, 1, 0, number % 2 == 0 ? "barrel[facing=up]" : "hay_block[axis=y]");
        return;
    }
    switch (number % 4) {
        case 0:  // stores
            put(0, 1, 0, "barrel[facing=up]");
            put(1, 1, 0, "barrel[facing=up]");
            put(0, 2, 0, "barrel[facing=north]");
            break;
        case 1:  // the guards' table
            put(0, 1, 0, "spruce_fence");
            put(0, 2, 0, "brown_carpet");
            put(-1, 1, 0, "spruce_stairs[facing=west,half=bottom]");
            put(1, 1, 0, "spruce_stairs[facing=east,half=bottom]");
            break;
        case 2:  // beds
            put(-1, 1, 0, "gray_bed[facing=north,part=head]");
            put(-1, 1, 1, "gray_bed[facing=north,part=foot]");
            put(0, 1, 0, "chest[facing=south]");
            put(1, 1, 0, "gray_bed[facing=north,part=head]");
            put(1, 1, 1, "gray_bed[facing=north,part=foot]");
            break;
        default:  // arrows and practice
            put(0, 1, 0, "fletching_table");
            put(1, 1, 0, "target[power=0]");
    }
}

}  // namespace

void round_tower(World& world, int cx, int cz, int foot, int floor_y, int top, int radius, const TowerStyle& style,
                 bool pointed, Dir door, const std::vector<TowerDoor>& upper) {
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

    // The stair: a ring of cells just inside the wall, passing each upper door as it goes round.
    const std::vector<std::pair<int, int>> ring = stair_ring(radius, inner);
    const auto cell_at = [&](Dir d) {
        std::size_t best = 0;
        for (std::size_t i = 0; i < ring.size(); ++i) {
            if (ring[i].first * dz(d) == ring[i].second * dx(d) && ring[i].first * dx(d) + ring[i].second * dz(d) > 0) {
                best = i;
            }
        }
        return best;
    };
    std::map<int, Dir> doors;  // by height; of two at one height the stair meets the first, and a floor leads to the other
    for (const TowerDoor& each : upper) {
        doors.try_emplace(each.y, each.side);
    }
    std::vector<std::pair<std::size_t, int>> stops;
    for (const auto& [y, side] : doors) {
        stops.emplace_back(cell_at(side), 2 * (y - floor_y));
    }
    const std::vector<Step> steps = plan_stair(ring.size(), (cell_at(door) + 2) % ring.size(), stops, 2 * (top - floor_y));

    // Floors, wherever somebody walking the stair would not hit their head on them.
    std::vector<int> levels;
    for (int y = floor_y + 6; y + 4 < top; y += 6) {
        if (std::ranges::none_of(doors, [&](const auto& d) { return std::abs(d.first - y) < 5; })) {
            levels.push_back(y);
        }
    }
    for (const auto& [y, side] : doors) {
        if (y > floor_y + 3 && y + 3 < top) {
            levels.push_back(y);
        }
    }
    std::ranges::sort(levels);
    const auto in_the_way = [&](std::size_t cell, int y) {
        return std::ranges::any_of(steps, [&](const Step& s) { return s.cell == cell && y >= s.block(floor_y) && y <= s.block(floor_y) + 3; });
    };
    const BlockId floor = world.id(style.floor);
    for (const int y : levels) {
        for (int x = cx - radius; x <= cx + radius; ++x) {
            for (int z = cz - radius; z <= cz + radius; ++z) {
                const auto on_ring = std::ranges::find(ring, std::pair{x - cx, z - cz});
                if (distance(x, z) <= inner && (on_ring == ring.end() || !in_the_way(static_cast<std::size_t>(on_ring - ring.begin()), y))) {
                    world.set(x, y, z, floor);
                }
            }
        }
    }
    for (std::size_t i = 0; i < ring.size(); ++i) {
        if (in_the_way(i, top)) {
            world.set(cx + ring[i].first, top, cz + ring[i].second, air);
        }
    }
    const BlockId low = world.id(style.step_slab + "[type=bottom]");
    const BlockId high = world.id(style.step_slab + "[type=top]");
    for (const Step& s : steps) {
        world.set(cx + ring[s.cell].first, s.block(floor_y), cz + ring[s.cell].second, s.halves % 2 != 0 ? low : high);
    }
    for (std::size_t i = 0; i < levels.size(); ++i) {
        world.set(cx, levels[i] - 1, cz, world.id("lantern[hanging=true]"));
        furnish_floor(world, cx, levels[i], cz, static_cast<int>(i) + cx + cz, radius >= 5);
    }
    world.set(cx, top - 1, cz, world.id("lantern[hanging=true]"));

    // Slits to look out of on every floor, then the doors.
    for (const int level : levels) {
        for (const Dir d : all_dirs) {
            const int x = cx + dx(d) * radius, z = cz + dz(d) * radius;
            if (world.get(x + dx(d), level + 2, z + dz(d)) == air) {
                world.set(x, level + 2, z, world.id("iron_bars"));
                world.set(x, level + 3, z, world.id("iron_bars"));
            }
        }
    }
    const auto open_door = [&](Dir side, int y, int reach) {
        for (int out = radius - 1; out <= radius + reach; ++out) {
            const int x = cx + dx(side) * out;
            const int z = cz + dz(side) * out;
            if (distance(x, z) > inner) {
                for (int h = 1; h <= 3; ++h) {
                    world.set(x, y + h, z, air);
                }
            }
        }
    };
    open_door(door, floor_y, 2);
    for (const TowerDoor& each : upper) {
        open_door(each.side, each.y, 1);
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
        world.set(cx, top + height + 2, cz, world.id(style.trim_wall));
        world.set(cx, top + height + 3, cz, world.id("waxed_lightning_rod[facing=up]"));
        // A lamp on a long chain from the point of the roof.
        world.set(cx, top + 4, cz, world.id("lantern[hanging=true]"));
        for (int y = top + 5; y < top + height && world.get(cx, y, cz) == air; ++y) {
            world.set(cx, y, cz, world.id("iron_chain[axis=y]"));
        }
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

#include "landmarks/walls.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <vector>

#include "landmarks/shapes.hpp"
#include "landmarks/tower.hpp"

namespace {

constexpr int wall_height = 12;

// The guardroom that sits across the wall over a gate. The wall walk runs through it, and the winch for the portcullis
// stands in the middle. `s` is where the road passes under, `floor` the height of the walk there.
void gate_room(World& world, const RoadSample& s, int road_width, int floor) {
    const Mix wall = world.mix({{"stone_bricks", 6}, {"polished_andesite", 2}, {"andesite", 1}, {"cracked_stone_bricks", 1}});
    const Mix slate = world.mix({{"deepslate_tiles", 6}, {"cracked_deepslate_tiles", 1}, {"deepslate_bricks", 1}});
    const double half_long = road_width / 2.0 + 3.6;  // along the wall
    constexpr double half_deep = 4.7;
    const int reach = static_cast<int>(half_long + half_deep) + 2;
    const int cx = static_cast<int>(s.x), cz = static_cast<int>(s.z);
    for (int z = cz - reach; z <= cz + reach; ++z) {
        for (int x = cx - reach; x <= cx + reach; ++x) {
            const double ox = x + 0.5 - s.x, oz = z + 0.5 - s.z;
            const double b = ox * s.along_x + oz * s.along_z;  // through the gate
            const double a = -ox * s.along_z + oz * s.along_x;
            const double in = std::min(half_long - std::abs(a), half_deep - std::abs(b));
            if (in < 0) {
                continue;
            }
            const Dir inward = half_long - std::abs(a) < half_deep - std::abs(b)
                                   ? towards(x, z, static_cast<int>(std::lround(x + s.along_z * a)), static_cast<int>(std::lround(z - s.along_x * a)))
                                   : towards(x, z, static_cast<int>(std::lround(x - s.along_x * b)), static_cast<int>(std::lround(z - s.along_z * b)));
            // It leans out over the wall on brackets.
            world.set(x, floor, z, in < 1.2 ? wall.at(x, floor, z) : world.id("spruce_planks"));
            world.set_if_air(x, floor - 1, z, in < 1.2 ? world.id(stairs("stone_brick", inward, true)) : wall.at(x, floor - 1, z));
            const bool edge = in < 1.2;
            for (int h = 1; h <= 5; ++h) {
                const bool way = std::abs(b) < 1.3 && h <= 3;             // where the wall walk comes in
                const bool slit = std::abs(a) < half_long - 2 && static_cast<int>(std::floor(a + 60)) % 3 == 0 && (h == 2 || h == 3);
                BlockId block = air;
                if (h == 5) {
                    block = wall.at(x, floor + h, z);
                } else if (edge && std::abs(a) > half_long - 1.2 && way) {
                    block = air;
                } else if (edge && slit) {
                    block = world.id("glass_pane");
                } else if (edge) {
                    block = wall.at(x, floor + h, z);
                }
                world.set(x, floor + h, z, block);
            }
            // A hipped roof within a low parapet.
            for (int h = 6; h <= 6 + static_cast<int>(in); ++h) {
                const bool top = h == 6 + static_cast<int>(in);
                world.set(x, floor + h, z, top ? world.id(stairs("deepslate_tile", inward)) : slate.at(x, floor + h, z));
            }
        }
    }
    const auto put = [&](double a, double b, int h, std::string_view what) {
        world.set_if_air(static_cast<int>(std::floor(s.x - s.along_z * a + s.along_x * b)), floor + h, static_cast<int>(std::floor(s.z + s.along_x * a + s.along_z * b)), world.id(what));
    };
    // The winch, its chain going down through the floor, and what a bored guard needs.
    put(0, 0, 1, "stripped_spruce_log[axis=y]");
    put(0, 0, 2, "grindstone[face=floor,facing=north]");
    put(-2.5, 2.2, 1, "barrel[facing=up]");
    put(2.5, 2.2, 1, "crafting_table");
    put(-2.5, -2.2, 1, "chest[facing=south]");
    put(2.5, -2.2, 1, "hay_block[axis=y]");
    put(-2, 0.6, 4, "lantern[hanging=true]");
    put(2, 0.6, 4, "lantern[hanging=true]");
}

}  // namespace

void build_city_wall(World& world, CityPlan& plan, std::uint64_t seed) {
    (void)seed;
    const Mix masonry = world.mix({{"stone_bricks", 7}, {"cracked_stone_bricks", 1}, {"mossy_stone_bricks", 1}, {"andesite", 2}, {"stone", 1}, {"cobblestone", 1}});
    const Mix foot = world.mix({{"cobblestone", 4}, {"mossy_cobblestone", 3}, {"stone_bricks", 2}, {"andesite", 1}});
    const Mix walk = world.mix({{"stone_bricks", 3}, {"polished_andesite", 2}, {"stone", 1}});
    const auto& line = plan.wall;

    // The height of the walk follows the land in gentle steps.
    std::vector<double> top(line.size());
    std::vector<bool> joined(line.size(), true);
    for (std::size_t i = 0; i < line.size(); ++i) {
        top[i] = plan.height(std::clamp(static_cast<int>(line[i].x), 0, region_size - 1), std::clamp(static_cast<int>(line[i].z), 0, region_size - 1));
        joined[i] = i > 0 && std::hypot(line[i].x - line[i - 1].x, line[i].z - line[i - 1].z) < 3;
    }
    // Up to the castle the land is steeper than anybody could walk along the top: there the wall is built higher below.
    constexpr double steepest = 0.7;
    const auto no_steeper = [&](std::size_t i, std::size_t next) {
        top[i] = std::max(top[i], top[next] - steepest * std::hypot(line[i].x - line[next].x, line[i].z - line[next].z));
    };
    for (std::size_t i = 1; i < line.size(); ++i) {
        if (joined[i]) {
            no_steeper(i, i - 1);
        }
    }
    for (std::size_t i = line.size(); i-- > 1;) {
        if (joined[i]) {
            no_steeper(i - 1, i);
        }
    }
    for (int round = 0; round < 80; ++round) {
        for (std::size_t i = 1; i + 1 < top.size(); ++i) {
            if (joined[i] && joined[i + 1]) {
                top[i] = std::max(top[i] - 0.25, 0.5 * top[i] + 0.25 * (top[i - 1] + top[i + 1]));
            }
        }
    }

    Map<int> nearest(-1);
    Map<float> distance(1e6f);
    for (std::size_t i = 0; i < line.size(); ++i) {
        for (int z = static_cast<int>(line[i].z) - 5; z <= static_cast<int>(line[i].z) + 5; ++z) {
            for (int x = static_cast<int>(line[i].x) - 5; x <= static_cast<int>(line[i].x) + 5; ++x) {
                if (!Map<int>::inside(x, z)) {
                    continue;
                }
                const auto d = static_cast<float>(std::hypot(x + 0.5 - line[i].x, z + 0.5 - line[i].z));
                if (d < distance(x, z)) {
                    distance(x, z) = d;
                    nearest(x, z) = static_cast<int>(i);
                }
            }
        }
    }
    const BlockId bars = world.id("iron_bars");
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const float d = distance(x, z);
            if (d > 3.9f) {
                continue;
            }
            if (plan.castle.contains(x, z)) {
                // Where the city wall dies into the castle's rock, its end is propped.
                if (z % 3 == 0) {
                    for (int y = plan.castle_y; y < static_cast<int>(top[static_cast<std::size_t>(nearest(x, z))]) + wall_height; ++y) {
                        world.set(x, y, z, masonry.at(x, y, z));
                    }
                }
                continue;
            }
            const auto i = static_cast<std::size_t>(nearest(x, z));
            const double exact = top[i] + wall_height;
            const int y1 = static_cast<int>(exact);
            const Use use = plan.use(x, z);
            const int ground = plan.ground(x, z);
            const bool buttress = i % 26 < 5;
            if (d > 2.8f) {
                // Outside the wall proper: buttresses, and brackets that carry the overhanging parapet.
                const Dir in = [&] {
                    const double ox = line[i].x - (x + 0.5), oz = line[i].z - (z + 0.5);
                    return std::abs(ox) > std::abs(oz) ? (ox > 0 ? Dir::east : Dir::west) : (oz > 0 ? Dir::south : Dir::north);
                }();
                if (buttress && use == Use::open) {
                    for (int y = ground; y < y1 - 3; ++y) {
                        world.set(x, y, z, (y < ground + 4 ? foot : masonry).at(x, y, z));
                    }
                    world.set(x, y1 - 3, z, world.id(std::format("stone_brick_stairs[facing={},half=bottom]", name_of(in))));
                }
                if (!is_road(use) || y1 > ground + 9) {
                    world.set_if_air(x, y1, z, world.id(std::format("stone_brick_stairs[facing={},half=top]", name_of(in))));
                    world.set_if_air(x, y1 + 1, z, masonry.at(x, y1 + 1, z));
                    if (i % 6 < 3) {
                        world.set_if_air(x, y1 + 2, z, masonry.at(x, y1 + 2, z));
                    } else {
                        world.set_if_air(x, y1 + 2, z, world.id("stone_brick_slab[type=bottom]"));
                    }
                }
                continue;
            }
            const bool gate = is_road(use);
            const bool water = use == Use::river || use == Use::sea;
            const int clear = gate ? ground + 7 : water ? plan.water(x, z) + 5 : ground;
            for (int y = clear + 1; y <= y1; ++y) {
                world.set(x, y, z, (y < ground + 4 ? foot : masonry).at(x, y, z));
            }
            if (water && d < 0.6f) {
                for (int y = plan.water(x, z) - 1; y <= clear; ++y) {
                    world.set(x, y, z, bars);
                }
            }
            if (gate && d < 0.6f) {
                world.set(x, clear, z, bars);  // the raised portcullis shows under the arch
                world.set(x, clear - 1, z, bars);
            }
            world.set(x, y1, z, walk.at(x, y1, z));
            if (exact - y1 >= 0.5) {
                world.set(x, y1 + 1, z, world.id("stone_brick_slab[type=bottom]"));
            }
        }
    }
    // Lamps along the walk, on the parapet.
    for (std::size_t i = 14; i < line.size(); i += 24) {
        for (int z = static_cast<int>(line[i].z) - 4; z <= static_cast<int>(line[i].z) + 4; ++z) {
            for (int x = static_cast<int>(line[i].x) - 4; x <= static_cast<int>(line[i].x) + 4; ++x) {
                const int y = static_cast<int>(top[i]) + wall_height + 2;
                if (Map<int>::inside(x, z) && nearest(x, z) == static_cast<int>(i) && distance(x, z) > 2.8f && distance(x, z) <= 3.9f &&
                    world.get(x, y, z) != air && world.get(x, y + 1, z) == air) {
                    world.set(x, y + 1, z, world.id("lantern[hanging=false]"));
                    x = z = region_size;
                }
            }
        }
    }

    // Towers at regular distances, and a pair at each gate.
    TowerStyle style = stone_tower(world);
    std::vector<Point> placed;
    const auto tower = [&](Point p, int radius, int extra, bool pointed, std::size_t i) {
        for (const Point& other : placed) {
            if (std::hypot(other.x - p.x, other.z - p.z) < 15) {
                return;
            }
        }
        const int cx = static_cast<int>(p.x);
        const int cz = static_cast<int>(p.z);
        int low = 1000;
        for (int z = cz - radius - 1; z <= cz + radius + 1; ++z) {
            for (int x = cx - radius - 1; x <= cx + radius + 1; ++x) {
                if (!Map<int>::inside(x, z) || is_road(plan.use(x, z)) || plan.use(x, z) == Use::river ||
                    plan.use(x, z) == Use::lot || plan.use(x, z) == Use::landmark) {
                    return;
                }
                low = std::min(low, plan.ground(x, z));
            }
        }
        // The door is on the city's side, where there is a level way out that is not the wall itself or somebody's house.
        const Dir across = p.x < 256 ? Dir::east : Dir::west, along = p.z < 300 ? Dir::south : Dir::north;
        const bool more_across = std::abs(256 - p.x) > std::abs(300 - p.z);
        Dir door = more_across ? across : along;
        const auto leads_out = [&](Dir d) {
            for (int out = radius + 2; out <= radius + 5; ++out) {
                const int x = cx + dx(d) * out, z = cz + dz(d) * out;
                if (!Map<int>::inside(x, z) || distance(x, z) <= 3.9f || (plan.use(x, z) != Use::open && !is_road(plan.use(x, z))) ||
                    (out > radius + 2 && std::abs(plan.ground(x, z) - plan.ground(x - dx(d), z - dz(d))) > 1)) {
                    return false;
                }
            }
            return true;
        };
        if (!leads_out(door) && leads_out(more_across ? along : across)) {
            door = more_across ? along : across;
        }
        const bool path = leads_out(door);
        for (int out = radius + 2; path && out <= radius + 5; ++out) {
            const int x = cx + dx(door) * out, z = cz + dz(door) * out;
            if (plan.use(x, z) == Use::open) {
                plan.use(x, z) = Use::apron;  // nobody plants a tree or a garden in front of it
            }
        }
        style.banner = placed.size() % 2 == 0 ? "red" : "blue";
        // Doors onto the wall walk, wherever the wall meets this tower.
        std::vector<TowerDoor> walks;
        const int here = nearest(cx, cz);
        for (const int side : {-1, 1}) {
            const int j = here + side * 2 * (radius + 1);
            if (here < 0 || j < 0 || j >= static_cast<int>(line.size()) || std::hypot(line[static_cast<std::size_t>(j)].x - p.x, line[static_cast<std::size_t>(j)].z - p.z) > 2 * radius + 4) {
                continue;
            }
            const Point& to = line[static_cast<std::size_t>(j)];
            const Dir way = towards(cx, cz, static_cast<int>(to.x), static_cast<int>(to.z));
            if (way != door) {
                walks.push_back({way, static_cast<int>(top[static_cast<std::size_t>(j)]) + wall_height});
            }
        }
        round_tower(world, cx, cz, low - 3, plan.ground(cx + dx(door) * (radius + 2), cz + dz(door) * (radius + 2)),
                    static_cast<int>(top[i]) + wall_height + extra, radius, style, pointed, door, walks);
        placed.push_back(p);
    };
    for (const int g : plan.gates) {
        const Road& road = plan.roads[static_cast<std::size_t>(g)];
        for (const RoadSample& s : road.samples) {
            const int x = static_cast<int>(s.x), z = static_cast<int>(s.z);
            if (!Map<int>::inside(x, z) || distance(x, z) > 0.5f) {
                continue;
            }
            const auto i = static_cast<std::size_t>(nearest(x, z));
            for (const int side : {-1, 1}) {
                for (int off = road.width / 2 + 7; off < road.width / 2 + 11; ++off) {
                    const std::size_t before = placed.size();
                    tower({s.x - s.along_z * side * off, s.z + s.along_x * side * off}, 5, 8, true, i);
                    if (placed.size() != before) {
                        break;
                    }
                }
            }
            gate_room(world, s, road.width, static_cast<int>(top[i]) + wall_height);
            break;
        }
    }
    for (std::size_t i = 10; i < line.size(); i += 2) {
        const bool far = std::ranges::all_of(placed, [&](const Point& p) { return std::hypot(p.x - line[i].x, p.z - line[i].z) > 42; });
        if (far) {
            tower(line[i], placed.size() % 3 == 0 ? 5 : 4, 5, placed.size() % 3 == 0, i);
        }
    }
}

void build_bridges(World& world, const CityPlan& plan) {
    const Mix stone = world.mix({{"stone_bricks", 6}, {"andesite", 2}, {"mossy_stone_bricks", 1}, {"cracked_stone_bricks", 1}});
    const Mix paving = world.mix({{"stone_bricks", 3}, {"polished_andesite", 3}, {"andesite", 2}, {"stone", 1}});
    const Mix boards = world.mix({{"spruce_planks", 4}, {"oak_planks", 1}, {"stripped_spruce_wood", 1}});
    const auto has_deck = [&](int x, int z) { return Map<int>::inside(x, z) && plan.deck(x, z) > 0; };

    // Each connected patch of deck is one bridge.
    Map<int> seen(0);
    int number = 0;
    for (int z0 = 0; z0 < region_size; ++z0) {
        for (int x0 = 0; x0 < region_size; ++x0) {
            if (!has_deck(x0, z0) || seen(x0, z0) != 0) {
                continue;
            }
            ++number;
            std::vector<std::pair<int, int>> cells{{x0, z0}};
            seen(x0, z0) = number;
            for (std::size_t i = 0; i < cells.size(); ++i) {
                for (const Dir d : all_dirs) {
                    const int x = cells[i].first + dx(d), z = cells[i].second + dz(d);
                    if (has_deck(x, z) && seen(x, z) == 0) {
                        seen(x, z) = number;
                        cells.emplace_back(x, z);
                    }
                }
            }
            int low_x = 1000, high_x = 0, low_z = 1000, high_z = 0;
            for (const auto& [x, z] : cells) {
                low_x = std::min(low_x, x);
                high_x = std::max(high_x, x);
                low_z = std::min(low_z, z);
                high_z = std::max(high_z, z);
            }
            const int across = static_cast<int>(cells.size()) / (high_x - low_x + 1);  // average width of the deck
            const bool wooden = across <= 4;
            const bool covered = across >= 6 && z0 > 395;
            const double middle = (low_x + high_x) / 2.0;
            const double reach = (high_x - low_x) / 2.0 + 1.5;
            for (const auto& [x, z] : cells) {
                const double h = plan.deck(x, z);
                const int y = static_cast<int>(h);
                const int water = plan.water(x, z);
                if (wooden) {
                    world.set(x, y, z, boards.at(x, y, z));
                    if (h - y >= 0.5) {
                        world.set(x, y + 1, z, world.id("spruce_slab[type=bottom]"));
                    }
                    if ((x - low_x) % 5 == 2 && !(has_deck(x, z - 1) && has_deck(x, z + 1))) {
                        for (int k = plan.ground(x, z); k < y; ++k) {
                            world.set(x, k, z, world.id("spruce_log[axis=y]"));
                        }
                    }
                } else {
                    // An arch from bank to bank: solid above the curve, open below it.
                    const double t = (x - middle) / reach;
                    const double curve = water + 1 + std::max(2.0, y - 2.5 - water) * std::sqrt(std::max(0.0, 1 - t * t));
                    for (int k = plan.ground(x, z); k < y; ++k) {
                        if (k > curve || std::abs(t) > 0.93) {
                            world.set(x, k, z, stone.at(x, k, z));
                        }
                    }
                    world.set(x, y, z, paving.at(x, y, z));
                    if (h - y >= 0.5) {
                        world.set(x, y + 1, z, world.id("stone_brick_slab[type=bottom]"));
                    }
                }
            }
            // Parapets along both edges, a little way onto the banks too.
            for (int x = low_x - 3; x <= high_x + 3; ++x) {
                for (const int side : {-1, 1}) {
                    int z = side < 0 ? low_z - 8 : high_z + 8;
                    const auto walkable = [&](int cz) { return has_deck(x, cz) || (Map<int>::inside(x, cz) && is_road(plan.use(x, cz))); };
                    while (z != (low_z + high_z) / 2 && !walkable(z)) {
                        z -= side;
                    }
                    if (!walkable(z) || !Map<int>::inside(x, z)) {
                        continue;
                    }
                    const int edge = z;
                    const int y = static_cast<int>(has_deck(x, edge) ? plan.deck(x, edge) : plan.height(x, edge));
                    if (wooden) {
                        world.set(x, y + 1, edge, world.id("spruce_fence"));
                        if ((x - low_x) % 6 == 0) {
                            world.set(x, y + 2, edge, world.id("spruce_fence"));
                            world.set(x, y + 3, edge, world.id("lantern[hanging=false]"));
                        }
                        continue;
                    }
                    const int out = edge + side;
                    // The parapet stands outside the roadway on its own corbel.
                    world.set(x, y, out, stone.at(x, y, out));
                    world.set_if_air(x, y - 1, out, world.id(std::format("stone_brick_stairs[facing={},half=top]", side < 0 ? "south" : "north")));
                    world.set(x, y + 1, out, stone.at(x, y + 1, out));
                    if ((x - low_x + 60) % 6 == 0 && !covered) {
                        world.set(x, y + 2, out, world.id("chiseled_stone_bricks"));
                        world.set(x, y + 3, out, world.id("stone_brick_wall"));
                        world.set(x, y + 4, out, world.id("lantern[hanging=false]"));
                    } else {
                        world.set(x, y + 2, out, world.id("stone_brick_slab[type=bottom]"));
                    }
                }
            }
            if (covered) {
                // Shops in a timber hall over the water. The roadway stays open down the middle.
                int y = 0;
                for (const auto& [x, z] : cells) {
                    y = std::max(y, static_cast<int>(plan.deck(x, z)));
                }
                const int z1 = low_z - 1, z2 = high_z + 1;
                const int eaves = y + 5;
                for (int x = low_x - 1; x <= high_x + 1; ++x) {
                    const bool post = (x - low_x + 1) % 4 == 0;
                    for (const int z : {z1, z2}) {
                        for (int k = y + 1; k <= eaves; ++k) {
                            if (post) {
                                world.set(x, k, z, world.id("spruce_log[axis=y]"));
                            } else if (k == eaves) {
                                world.set(x, k, z, world.id("spruce_log[axis=x]"));
                            } else if (k == y + 1 || k == y + 4) {
                                world.set(x, k, z, world.id("white_terracotta"));
                            } else {
                                world.set(x, k, z, world.id("glass_pane"));
                            }
                        }
                        // Counters with goods along the inside.
                        if (!post) {
                            const int inside = z == z1 ? z1 + 1 : z2 - 1;
                            world.set(x, y + 1, inside, world.id((x & 1) != 0 ? "barrel[facing=up]" : "spruce_slab[type=top]"));
                        }
                    }
                    const int half = (z2 - z1) / 2 + 1;
                    for (int k = 0; k <= half; ++k) {
                        const bool end = x == low_x - 1 || x == high_x + 1;
                        const std::string stairs = end ? "dark_oak_stairs" : "brick_stairs";
                        world.set(x, eaves + k, z1 - 1 + k, world.id(stairs + "[facing=south,half=bottom]"));
                        world.set(x, eaves + k, z2 + 1 - k, world.id(stairs + "[facing=north,half=bottom]"));
                        if (k > 0) {
                            // Boards under the tiles join each course to the next.
                            world.set_if_air(x, eaves + k - 1, z1 - 1 + k, world.id("spruce_planks"));
                            world.set_if_air(x, eaves + k - 1, z2 + 1 - k, world.id("spruce_planks"));
                        }
                        if (end) {
                            for (int z = z1 + k; z <= z2 - k; ++z) {
                                world.set_if_air(x, eaves + k, z, world.id("spruce_planks"));
                            }
                        }
                    }
                    world.set(x, eaves + half + 1, (z1 + z2) / 2, world.id("brick_slab[type=bottom]"));
                    if ((x - low_x) % 4 == 1) {
                        for (int z = z1 + 1; z < z2; ++z) {
                            world.set(x, eaves, z, world.id("spruce_log[axis=z]"));
                        }
                        world.set(x, eaves - 1, (z1 + z2) / 2, world.id("lantern[hanging=true]"));
                    }
                }
            }
        }
    }
}

#include "detail/nature.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace {

void leaf_ball(World& world, double cx, double cy, double cz, double rx, double ry, BlockId leaves, std::uint64_t seed) {
    for (int y = static_cast<int>(cy - ry) - 1; y <= static_cast<int>(cy + ry) + 1; ++y) {
        for (int z = static_cast<int>(cz - rx) - 1; z <= static_cast<int>(cz + rx) + 1; ++z) {
            for (int x = static_cast<int>(cx - rx) - 1; x <= static_cast<int>(cx + rx) + 1; ++x) {
                const double a = (x - cx) / rx, b = (y - cy) / ry, c = (z - cz) / rx;
                if (a * a + b * b + c * c < 0.75 + 0.45 * unit_at(seed, x, y, z)) {
                    world.set_if_air(x, y, z, leaves);
                }
            }
        }
    }
}

// A branch or leaning trunk whose blocks all touch, side to side, so the tree is one piece.
void limb(World& world, double x0, double y0, double z0, double x1, double y1, double z1, const std::array<BlockId, 3>& log) {
    int x = static_cast<int>(std::lround(x0)), y = static_cast<int>(std::lround(y0)), z = static_cast<int>(std::lround(z0));
    const int steps = std::max(1, static_cast<int>(std::ceil(4 * std::max({std::abs(x1 - x0), std::abs(y1 - y0), std::abs(z1 - z0)}))));
    // Bark runs along whichever way the branch mostly grows.
    const double ax = std::abs(x1 - x0), ay = std::abs(y1 - y0), az = std::abs(z1 - z0);
    const BlockId wood = ay >= ax && ay >= az ? log[1] : ax >= az ? log[0] : log[2];
    world.set(x, y, z, wood);
    for (int i = 1; i <= steps; ++i) {
        const double t = static_cast<double>(i) / steps;
        const int nx = static_cast<int>(std::lround(lerp(x0, x1, t))), ny = static_cast<int>(std::lround(lerp(y0, y1, t))), nz = static_cast<int>(std::lround(lerp(z0, z1, t)));
        while (x != nx || y != ny || z != nz) {
            if (y != ny) {
                y += ny > y ? 1 : -1;
            } else if (x != nx) {
                x += nx > x ? 1 : -1;
            } else {
                z += nz > z ? 1 : -1;
            }
            world.set(x, y, z, wood);
        }
    }
}

}  // namespace

void grow_tree(World& world, int x, int y, int z, Tree kind, Rng rng) {
    const auto leaves = [&](std::string_view wood) { return world.id(std::string(wood) + "_leaves[persistent=true]"); };
    const auto log = [&](std::string_view wood) { return world.id(std::string(wood) + "_log[axis=y]"); };
    const auto logs = [&](std::string_view wood) {
        const std::string name = std::string(wood) + "_log[axis=";
        return std::array{world.id(name + "x]"), world.id(name + "y]"), world.id(name + "z]")};
    };
    const std::uint64_t seed = rng.bits();
    switch (kind) {
        case Tree::spruce:
        case Tree::pine: {
            const int height = kind == Tree::pine ? rng.pick(13, 21) : rng.pick(8, 14);
            const BlockId trunk = log("spruce");
            const BlockId needles = leaves("spruce");
            const int bare = kind == Tree::pine ? height / 3 : 2;
            for (int h = bare; h <= height + 1; ++h) {
                // Tiers of branches that narrow towards the top.
                const double t = static_cast<double>(h - bare) / (height + 1 - bare);
                const double r = (1 - t) * (kind == Tree::pine ? 3.4 : 4.0) * ((h - bare) % 3 == 0 ? 1.0 : (h - bare) % 3 == 1 ? 0.72 : 0.45) + 0.35;
                for (int dz = -4; dz <= 4; ++dz) {
                    for (int dx = -4; dx <= 4; ++dx) {
                        if (std::hypot(dx, dz) < r + 0.35 * unit_at(seed, dx, h, dz)) {
                            world.set_if_air(x + dx, y + h, z + dz, needles);
                        }
                    }
                }
            }
            for (int h = 0; h < height; ++h) {
                world.set(x, y + h, z, trunk);
            }
            break;
        }
        case Tree::cypress: {
            const int height = rng.pick(9, 14);
            const BlockId green = leaves("dark_oak");
            for (int h = 1; h <= height; ++h) {
                const double t = static_cast<double>(h) / height;
                const double r = 0.6 + 1.35 * std::sin(std::min(1.0, t * 1.25 + 0.12) * 3.0);
                for (int dz = -2; dz <= 2; ++dz) {
                    for (int dx = -2; dx <= 2; ++dx) {
                        if (std::hypot(dx, dz) < r) {
                            world.set_if_air(x + dx, y + h, z + dz, green);
                        }
                    }
                }
            }
            for (int h = 0; h < height - 2; ++h) {
                world.set(x, y + h, z, log("dark_oak"));
            }
            break;
        }
        default: {
            const std::string_view wood = kind == Tree::birch ? "birch" : kind == Tree::cherry ? "cherry" : kind == Tree::willow ? "mangrove" : "oak";
            const BlockId crown = leaves(wood);
            const int height = kind == Tree::birch ? rng.pick(7, 10) : rng.pick(5, 8);
            // The trunk leans, then splits into limbs that each carry a cloud of leaves.
            const std::array<BlockId, 3> wooden = logs(wood);
            const double lean_x = rng.range(-0.18, 0.18), lean_z = rng.range(-0.18, 0.18);
            const double tx = x + lean_x * (height - 1), tz = z + lean_z * (height - 1);
            limb(world, x, y, z, tx, y + height - 1, tz, {wooden[1], wooden[1], wooden[1]});
            const int limbs = kind == Tree::birch ? 2 : rng.pick(3, 4);
            const double turn = rng.range(0, 6.28);
            for (int i = 0; i < limbs; ++i) {
                const double angle = turn + i * 6.28 / limbs;
                const double reach = kind == Tree::birch ? 1.2 : rng.range(1.8, 3.0);
                const double ex = tx + std::cos(angle) * reach, ez = tz + std::sin(angle) * reach;
                const double ey = y + height - 1 + rng.range(-0.5, 1.8);
                limb(world, tx, y + height - 2, tz, ex, ey, ez, wooden);
                leaf_ball(world, ex, ey + 0.6, ez, rng.range(2.0, 2.8), rng.range(1.5, 2.1), crown, seed + static_cast<std::uint64_t>(i));
            }
            leaf_ball(world, tx, y + height + 1.2, tz, kind == Tree::birch ? 2.0 : 2.7, kind == Tree::birch ? 2.4 : 1.9, crown, seed ^ 77);
        }
    }
}

void plant_everything(World& world, const CityPlan& plan, std::uint64_t seed) {
    const std::uint64_t base = stream_seed(seed, "nature");
    Rng rng(base);
    const auto open_around = [&](int x, int z, int reach) {
        const Rect& castle = plan.castle;
        if (x > castle.x0 - 5 && x < castle.x1 + 5 && z > castle.z0 - 5 && z < castle.z1 + 5) {
            return false;  // no captain lets trees grow against the walls
        }
        for (int dz = -reach; dz <= reach; ++dz) {
            for (int dx = -reach; dx <= reach; ++dx) {
                if (Map<int>::inside(x + dx, z + dz) && plan.use(x + dx, z + dz) != Use::open) {
                    return false;
                }
            }
        }
        return true;
    };
    const auto in_town = [&](int x, int z) {
        for (int r = 4; r <= 28; r += 8) {
            for (const Dir d : all_dirs) {
                const int nx = x + dx(d) * r, nz = z + dz(d) * r;
                if (Map<int>::inside(nx, nz) && plan.use(nx, nz) == Use::lot) {
                    return true;
                }
            }
        }
        return false;
    };
    const BlockId grass_block = world.id("grass_block[snowy=false]");
    const BlockId podzol = world.id("podzol[snowy=false]");
    const BlockId moss = world.id("moss_block");
    const BlockId coarse = world.id("coarse_dirt");
    const auto fertile = [&](BlockId id) { return id == grass_block || id == podzol || id == moss || id == coarse; };

    // Trees stand on a jittered grid, so they never crowd but never line up either.
    for (int gz = 0; gz < region_size; gz += 5) {
        for (int gx = 0; gx < region_size; gx += 5) {
            const int x = gx + rng.pick(0, 4);
            const int z = gz + rng.pick(0, 4);
            const double roll = rng.unit();
            Rng own(rng.bits());
            if (!Map<int>::inside(x, z) || plan.use(x, z) != Use::open) {
                continue;
            }
            const int y = plan.ground(x, z);
            if (!fertile(world.get(x, y, z)) || world.get(x, y + 1, z) != air || world.get(x, y + 8, z) != air) {
                continue;
            }
            if (in_town(x, z)) {
                const double chance = z < 290 && x > 175 && x < 320 ? 0.6 : 0.34;
                if (roll < chance && open_around(x, z, 1)) {
                    const District district = district_at(plan, x, z);
                    const Tree kind = district == District::nobles ? (own.chance(0.45) ? Tree::cherry : own.chance(0.6) ? Tree::cypress : Tree::birch)
                                      : district == District::cathedral ? (own.chance(0.6) ? Tree::cypress : Tree::birch)
                                                                        : (own.chance(0.6) ? Tree::oak : Tree::birch);
                    grow_tree(world, x, y + 1, z, kind, own);
                }
                continue;
            }
            const double wood = fbm2(base ^ 5, x / 60.0, z / 60.0, 3);
            const double density = smoothstep(0.36, 0.6, wood) * 0.85 + 0.05;
            if (roll < density && plan.wall_distance(x, z) > 9 && open_around(x, z, 1)) {
                const double cold = y / 165.0 + 0.35 * (noise2(base ^ 6, x / 40.0, z / 40.0) - 0.5);
                const Tree kind = cold > 0.8 ? (own.chance(0.5) ? Tree::spruce : Tree::pine)
                                  : cold > 0.62 ? (own.chance(0.4) ? Tree::pine : own.chance(0.5) ? Tree::birch : Tree::oak)
                                                : (own.chance(0.7) ? Tree::oak : Tree::birch);
                grow_tree(world, x, y + 1, z, kind, own);
            }
        }
    }

    static constexpr std::array flowers{"poppy", "dandelion", "cornflower", "oxeye_daisy", "azure_bluet", "allium", "pink_tulip", "red_tulip"};
    const BlockId short_grass = world.id("short_grass");
    const BlockId fern = world.id("fern");
    const BlockId bush = world.id("oak_leaves[persistent=true]");
    const BlockId azalea = world.id("flowering_azalea_leaves[persistent=true]");
    const BlockId boulder = world.id("mossy_cobblestone");
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            if (plan.use(x, z) != Use::open) {
                continue;
            }
            const int y = plan.ground(x, z);
            if (!fertile(world.get(x, y, z)) || world.get(x, y + 1, z) != air) {
                continue;
            }
            const double roll = unit_at(base ^ 9, x, y, z);
            const double meadow = noise2(base ^ 10, x / 11.0, z / 11.0);
            if (roll < 0.28) {
                world.set(x, y + 1, z, y > 135 && roll < 0.14 ? fern : short_grass);
            } else if (roll < 0.28 + 0.09 * meadow) {
                const int kind = static_cast<int>(noise2(base ^ 11, x / 17.0, z / 17.0) * 16) % static_cast<int>(flowers.size());
                world.set(x, y + 1, z, world.id(flowers[static_cast<std::size_t>(kind)]));
            } else if (roll > 0.985) {
                world.set(x, y + 1, z, roll > 0.995 ? azalea : bush);
            } else if (roll > 0.982) {
                world.set(x, y + 1, z, boulder);
            }
        }
    }
}

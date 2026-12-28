#include "country/airsea_kit.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <queue>
#include <tuple>
#include <vector>

#include "core/block_state.hpp"
#include "detail/nature.hpp"
#include "landmarks/shapes.hpp"

namespace airsea {

namespace {

constexpr double kSteepestDrive = 0.4;  // blocks up for each block along

// Finds a way over the finished land with Dijkstra's search, then lays the drive along it.
class DriveLayer {
public:
    DriveLayer(World& world, const Atlas& atlas, const Site& site, double half_width)
        : w_(world), site_(site), half_(half_width), height_(kCells), blocked_(kCells, 0), target_(kCells, 0) {
        const int rx = floor_region(world.x0()), rz = floor_region(world.z0());
        std::vector<std::uint8_t> natural;
        for (const std::string& text : world.palette().states()) {
            natural.push_back(kind_of(BlockState(text)));
        }
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                int y = top_y - 1;
                while (y > bottom_y && natural[w_.get(w_.x0() + x, y, w_.z0() + z)] == kThin) {
                    --y;
                }
                height_[at(x, z)] = y;
                blocked_[at(x, z)] = natural[w_.get(w_.x0() + x, y, w_.z0() + z)] == kBuilt ? 1 : 0;
            }
        }
        for (const Site& other : sites_in(atlas, rx, rz)) {
            const int spare = other.x0 == site.x0 && other.z0 == site.z0 ? 0 : 3;
            for (int z = std::max(0, other.z0 - spare - w_.z0()); z <= std::min(region_size - 1, other.z1 + spare - w_.z0()); ++z) {
                for (int x = std::max(0, other.x0 - spare - w_.x0()); x <= std::min(region_size - 1, other.x1 + spare - w_.x0()); ++x) {
                    blocked_[at(x, z)] = 1;
                }
            }
        }
        for (const auto& road : atlas.roads(rx, rz)) {
            const double half = half_width_of(road->kind);
            for (const RoadPoint& p : road->points) {
                const bool wanted = (road->kind == RoadKind::paved || road->kind == RoadKind::dirt) && p.carried == Carried::ground &&
                                    std::hypot(p.x - site.road_x, p.z - site.road_z) < 40;
                if (p.carried == Carried::tunnel) {
                    continue;
                }
                for (int z = static_cast<int>(p.z - half) - w_.z0(); z <= static_cast<int>(p.z + half) - w_.z0(); ++z) {
                    for (int x = static_cast<int>(p.x - half) - w_.x0(); x <= static_cast<int>(p.x + half) - w_.x0(); ++x) {
                        if (x < 0 || z < 0 || x >= region_size || z >= region_size) {
                            continue;
                        }
                        target_[at(x, z)] = wanted ? 1 : target_[at(x, z)];
                        blocked_[at(x, z)] = wanted ? 0 : target_[at(x, z)] != 0 ? 0 : 1;
                    }
                }
            }
        }
    }

    bool lay(int x, int z, Dir out) {
        const std::vector<Vec3> way = find(x - w_.x0() + dx(out), z - w_.z0() + dz(out));
        if (way.empty()) {
            return false;
        }
        // Rounded corners, then a height that climbs evenly from the site to the road.
        std::vector<Step> steps;
        const int count = static_cast<int>(way.size());
        for (int i = 0; i < count; ++i) {
            const int reach = std::min({5, i, count - 1 - i});
            Step step{0, 0, 0};
            for (int k = i - reach; k <= i + reach; ++k) {
                step.x += way[static_cast<std::size_t>(k)].x + 0.5;
                step.z += way[static_cast<std::size_t>(k)].z + 0.5;
                step.y += way[static_cast<std::size_t>(k)].y;
            }
            step.x /= 2 * reach + 1;
            step.z /= 2 * reach + 1;
            step.y /= 2 * reach + 1;
            steps.push_back(step);
        }
        steps.front().y = site_.ground;
        for (std::size_t i = 1; i < steps.size(); ++i) {
            steps[i].y = std::clamp(steps[i].y, steps[i - 1].y - kSteepestDrive, steps[i - 1].y + kSteepestDrive);
        }
        for (std::size_t i = steps.size() - 1; i-- > 0;) {
            const double free = i == 0 ? 0 : 1;
            steps[i].y = free * std::clamp(steps[i].y, steps[i + 1].y - kSteepestDrive, steps[i + 1].y + kSteepestDrive) + (1 - free) * site_.ground;
        }
        paint(steps);
        return true;
    }

private:
    static constexpr std::size_t kCells = static_cast<std::size_t>(region_size) * region_size;
    enum Kind : std::uint8_t { kThin, kLand, kWet, kBuilt };
    struct Step {
        double x, y, z;
    };

    static int floor_region(int v) { return v >= 0 ? v / region_size : -((region_size - 1 - v) / region_size); }
    static std::size_t at(int x, int z) { return static_cast<std::size_t>(z) * region_size + static_cast<std::size_t>(x); }

    static std::uint8_t kind_of(const BlockState& state) {
        static constexpr std::array<std::string_view, 27> kNatural{
            "grass_block", "moss_block", "coarse_dirt", "podzol", "snow_block", "sand", "red_sand", "smooth_sandstone", "sandstone", "stone", "andesite", "tuff",
            "dirt", "gravel", "terracotta", "orange_terracotta", "red_sandstone", "yellow_terracotta", "brown_terracotta", "white_terracotta", "cobblestone",
            "clay", "diorite", "granite", "rooted_dirt", "calcite", "mud"};
        static constexpr std::array<std::string_view, 12> kThinNames{"air", "short_grass", "tall_grass", "fern", "large_fern", "dead_bush", "snow", "poppy",
                                                                     "dandelion", "cactus", "vine", "leaf_litter"};
        if (std::ranges::contains(kThinNames, state.name) || state.ends_with("_leaves") || state.ends_with("_log")) {
            return kThin;
        }
        return state.name == "water" || state.name == "ice" ? kWet : std::ranges::contains(kNatural, state.name) ? kLand : kBuilt;
    }

    std::vector<Vec3> find(int x, int z) const {
        constexpr int kMargin = 6;  // from the region's border
        const auto usable = [&](int cx, int cz) { return cx >= kMargin && cz >= kMargin && cx < region_size - kMargin && cz < region_size - kMargin && blocked_[at(cx, cz)] == 0; };
        if (!usable(x, z)) {
            return {};
        }
        std::vector<int> cost(kCells, std::numeric_limits<int>::max()), from(kCells, -1);
        // Whole-number costs, and the cell's own number to break ties, keep the answer the same everywhere.
        std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, std::greater<>> queue;
        cost[at(x, z)] = 0;
        queue.emplace(0, static_cast<int>(at(x, z)));
        int goal = -1;
        while (!queue.empty()) {
            const auto [paid, cell] = queue.top();
            queue.pop();
            const auto here = static_cast<std::size_t>(cell);
            if (paid != cost[here]) {
                continue;
            }
            if (target_[here] != 0) {
                goal = cell;
                break;
            }
            const int cx = cell % region_size, cz = cell / region_size;
            for (const auto& [ox, oz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}}) {
                const int nx = cx + ox, nz = cz + oz;
                if (!usable(nx, nz)) {
                    continue;
                }
                const auto next = at(nx, nz);
                int price = (ox != 0 && oz != 0 ? 14 : 10) + 10 * std::abs(height_[next] - height_[here]) + (height_[next] <= sea_level ? 30 : 0);
                for (const auto& [ax, az] : {std::pair{5, 0}, {-5, 0}, {0, 5}, {0, -5}}) {
                    price += usable(nx + ax, nz + az) ? 0 : 9;  // rather not close to walls
                }
                if (paid + price < cost[next]) {
                    cost[next] = paid + price;
                    from[next] = cell;
                    queue.emplace(cost[next], static_cast<int>(next));
                }
            }
        }
        std::vector<Vec3> way;
        for (int cell = goal; cell >= 0; cell = from[static_cast<std::size_t>(cell)]) {
            way.push_back({cell % region_size, height_[static_cast<std::size_t>(cell)], cell / region_size});
        }
        std::ranges::reverse(way);
        return way;
    }

    void paint(const std::vector<Step>& steps) {
        constexpr int kBank = 9;
        std::vector<float> near(kCells, 1e6f);
        std::vector<int> which(kCells, -1);
        for (std::size_t i = 0; i < steps.size(); ++i) {
            const int reach = static_cast<int>(half_) + kBank;
            const int px = static_cast<int>(steps[i].x), pz = static_cast<int>(steps[i].z);
            for (int z = std::max(0, pz - reach); z <= std::min(region_size - 1, pz + reach); ++z) {
                for (int x = std::max(0, px - reach); x <= std::min(region_size - 1, px + reach); ++x) {
                    const auto away = static_cast<float>(std::hypot(x + 0.5 - steps[i].x, z + 0.5 - steps[i].z));
                    if (away < near[at(x, z)]) {
                        near[at(x, z)] = away;
                        which[at(x, z)] = static_cast<int>(i);
                    }
                }
            }
        }
        const Mix asphalt = w_.mix({{"polished_deepslate", 4}, {"gray_concrete", 3}, {"deepslate_tiles", 1}});
        const Mix edge = w_.mix({{"andesite", 2}, {"cobblestone", 1}, {"polished_andesite", 1}});
        const Mix filling = w_.mix({{"stone", 3}, {"andesite", 1}, {"cobblestone", 1}});
        const BlockId slab = w_.id("polished_deepslate_slab[type=bottom]"), edge_slab = w_.id("andesite_slab[type=bottom]"), line = w_.id("white_concrete");
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const auto cell = at(x, z);
                if (which[cell] < 0 || blocked_[cell] != 0 || target_[cell] != 0) {
                    continue;
                }
                const Step& step = steps[static_cast<std::size_t>(which[cell])];
                const double beyond = near[cell] - half_;
                const int gx = w_.x0() + x, gz = w_.z0() + z, old = height_[cell];
                const int level = static_cast<int>(std::floor(step.y + 0.25));
                if (beyond > 0) {
                    // Banks beside it rise or fall two blocks for every three outwards.
                    const int give = static_cast<int>(std::max(0.0, beyond - 1) * 0.7);
                    const int target = std::clamp(old, level - give, level + give);
                    const BlockId skin = w_.get(gx, old, gz);
                    if (target != old) {
                        for (int y = old + 1; y < target; ++y) {
                            w_.set(gx, y, gz, filling.at(gx, y, gz));
                        }
                        for (int y = target + 1; y <= std::max(old + 1, target + 1); ++y) {
                            w_.set(gx, y, gz, air);
                        }
                        w_.set(gx, target, gz, old <= sea_level ? filling.at(gx, target, gz) : skin);
                    }
                    continue;
                }
                for (int y = old + 1; y < level; ++y) {
                    w_.set(gx, y, gz, filling.at(gx, y, gz));
                }
                for (int y = level + 1; y <= std::max(old + 1, level + 5); ++y) {
                    w_.set(gx, y, gz, air);
                }
                const bool rim = beyond > -1;
                w_.set(gx, level - 1, gz, filling.at(gx, level - 1, gz));
                w_.set(gx, level, gz, rim ? edge.at(gx, level, gz) : near[cell] < 0.6 && which[cell] % 7 < 3 ? line : asphalt.at(gx, level, gz));
                if (step.y - level >= 0.25) {
                    w_.set(gx, level + 1, gz, rim ? edge_slab : slab);
                }
            }
        }
    }

    World& w_;
    const Site& site_;
    double half_;
    std::vector<int> height_;
    std::vector<std::uint8_t> blocked_, target_;
};

}  // namespace

Bounds bounds_of(const Site& site) { return {site.x0, site.z0, site.x1, site.z1}; }

bool lay_drive(World& world, const Atlas& atlas, const Site& site, int x, int z, Dir out, double half_width) {
    return DriveLayer(world, atlas, site, half_width).lay(x, z, out);
}

void car(const Draft& at, std::uint64_t seed) {
    static constexpr std::array kPaints{"white", "light_gray", "gray", "black", "red", "blue", "light_blue", "green", "yellow", "brown"};
    const std::string_view paint = kPaints[static_cast<std::size_t>(seed % kPaints.size())];
    const std::string body = std::format("{}_concrete", paint), low = std::format("{}_concrete_slab[type=bottom]", paint);
    for (const int x : {1, 3}) {
        at.put(x, 1, 0, "polished_blackstone");
        at.put(x, 1, 2, "polished_blackstone");
    }
    for (const int x : {0, 2, 4}) {
        at.put(x, 1, 0, body);
        at.put(x, 1, 2, body);
    }
    at.box(0, 1, 1, 4, 1, 1, body);
    // A lower bonnet in front, then the windows under a painted roof.
    at.put(1, 2, 0, std::format("{}_concrete_stairs[facing=east,half=bottom]", paint));
    at.put(1, 2, 1, std::format("{}_concrete_stairs[facing=east,half=bottom]", paint));
    at.put(1, 2, 2, std::format("{}_concrete_stairs[facing=east,half=bottom]", paint));
    at.box(2, 2, 0, 3, 2, 2, "gray_stained_glass");
    at.box(4, 2, 0, 4, 2, 2, seed / 16 % 2 == 0 ? std::string("gray_stained_glass") : low);
    at.box(2, 3, 0, seed / 16 % 2 == 0 ? 4 : 3, 3, 2, low);
}

void van(const Draft& at, std::string_view colour, bool flashing) {
    const std::string body = std::format("{}_concrete", colour);
    at.box(0, 1, 0, 5, 1, 2, body);
    for (const int x : {1, 4}) {
        at.put(x, 1, 0, "polished_blackstone");
        at.put(x, 1, 2, "polished_blackstone");
    }
    at.box(0, 2, 0, 0, 2, 2, std::format("{}_concrete_stairs[facing=east,half=bottom]", colour));
    at.box(1, 2, 0, 1, 2, 2, "gray_stained_glass");
    at.box(2, 2, 0, 5, 2, 2, body);
    at.box(1, 3, 0, 5, 3, 2, std::format("{}_concrete_slab[type=bottom]", colour));
    if (flashing) {
        at.put(1, 3, 1, "verdant_froglight[axis=y]");
        at.box(2, 1, 0, 3, 1, 0, "white_concrete");
        at.box(2, 1, 2, 3, 1, 2, "white_concrete");
    }
}

void lorry(const Draft& at, std::string_view cab, std::string_view box) {
    const std::string paint = std::format("{}_concrete", cab), load = std::format("{}_concrete", box);
    at.box(0, 1, 0, 12, 1, 2, "gray_concrete");
    for (const int x : {1, 4, 9, 11}) {
        at.put(x, 1, 0, "polished_blackstone");
        at.put(x, 1, 2, "polished_blackstone");
    }
    at.box(0, 2, 0, 2, 3, 2, paint);
    at.box(0, 3, 0, 1, 3, 2, "gray_stained_glass");
    at.box(0, 4, 0, 2, 4, 2, std::format("{}_concrete_slab[type=bottom]", cab));
    at.box(4, 2, 0, 12, 4, 2, load);
    at.box(4, 3, 0, 12, 3, 0, "white_concrete");
    at.box(4, 3, 2, 12, 3, 2, "white_concrete");
}

Draft beside_kerb(const Draft& at, int length) {
    return at.mirrored() ? at.part(length - 1, 0, 0, Dir::west, Dir::south) : at.part(0, 0, 0);
}

void bus(const Draft& at, std::string_view colour) {
    const std::string body = std::format("{}_concrete", colour);
    at.box(0, 1, 0, 10, 1, 2, body);
    for (const int x : {2, 8}) {
        at.put(x, 1, 0, "polished_blackstone");
        at.put(x, 1, 2, "polished_blackstone");
    }
    at.walls(0, 2, 0, 10, 3, 2, "gray_stained_glass");
    at.clear(1, 2, 1, 9, 3, 1);
    for (const int x : {0, 3, 7, 10}) {
        at.box(x, 2, 0, x, 3, 0, body);
        at.box(x, 2, 2, x, 3, 2, body);
    }
    at.box(0, 4, 0, 10, 4, 2, std::format("{}_concrete_slab[type=bottom]", colour));
    at.clear(1, 1, 2, 1, 3, 2);  // the door, on the side of the pavement
    at.put(1, 1, 2, std::format("{}_concrete_slab[type=bottom]", colour));
}

void street_lamp(const Draft& at, Dir arm) {
    at.put(0, 1, 0, "polished_deepslate_wall");
    at.put(0, 2, 0, "polished_deepslate_wall");
    for (int y = 3; y <= 6; ++y) {
        at.put(0, y, 0, "iron_bars");
    }
    for (int i = 0; i <= 2; ++i) {
        at.put(dx(arm) * i, 7, dz(arm) * i, "smooth_stone_slab[type=bottom]");
    }
    at.put(dx(arm) * 2, 6, dz(arm) * 2, "sea_lantern");
}

void floodlight(const Draft& at, int height) {
    at.put(0, 1, 0, "polished_andesite");
    for (int y = 2; y < height; ++y) {
        at.put(0, y, 0, "andesite_wall");
    }
    for (int x = -2; x <= 2; ++x) {
        at.put(x, height, 0, x == 0 ? "polished_andesite" : "smooth_stone_slab[type=bottom]");
        if (x != 0) {
            at.put(x, height - 1, 0, "sea_lantern");
        }
    }
}

void bench(const Draft& at) {
    for (int x = 0; x < 3; ++x) {
        at.put(x, 1, 0, "spruce_stairs[facing=north,half=bottom]");
    }
}

void hedge(const Draft& draft, int x0, int z0, int x1, int z1) {
    draft.box(x0, 1, z0, x1, 1, z1, draft.mix({{"oak_leaves[persistent=true]", 3}, {"azalea_leaves[persistent=true]", 1}}));
}

void tree(const Draft& draft, int x, int z, Climate climate, std::uint64_t seed) {
    Rng rng(seed);
    const int wx = draft.wx(x, z), wz = draft.wz(x, z);
    if (climate == Climate::dry) {
        // A palm: a slightly bent trunk under a crown of long leaves.
        const int height = rng.pick(6, 8), lean = rng.pick(-1, 1);
        const auto bend = [&](int y) { return y > height / 2 ? lean : 0; };
        for (int y = 1; y <= height; ++y) {
            draft.put(x + bend(y), y, z, "stripped_jungle_log[axis=y]");
        }
        const int cx = x + bend(height);
        draft.put(cx, height + 1, z, "jungle_leaves[persistent=true]");
        for (const Dir d : all_dirs) {
            for (int i = 1; i <= 3; ++i) {
                draft.put(cx + dx(d) * i, height + (i == 3 ? 0 : 1), z + dz(d) * i, "jungle_leaves[persistent=true]");
            }
            const Dir side = turn(d, 1);
            draft.put(cx + dx(d) + dx(side), height + 1, z + dz(d) + dz(side), "jungle_leaves[persistent=true]");
            draft.put(cx + (dx(d) + dx(side)) * 2, height, z + (dz(d) + dz(side)) * 2, "jungle_leaves[persistent=true]");
        }
        return;
    }
    const Tree kind = climate == Climate::cold ? (rng.chance(0.6) ? Tree::spruce : Tree::pine) : rng.chance(0.5) ? Tree::birch : Tree::oak;
    grow_tree(draft.world(), wx, draft.wy(1), wz, kind, rng);
}

void wire_fence(const Draft& draft, int x0, int z0, int x1, int z1, int height) {
    const int steps = std::max(std::abs(x1 - x0), std::abs(z1 - z0));
    for (int i = 0; i <= steps; ++i) {
        const int x = steps == 0 ? x0 : x0 + (x1 - x0) * i / steps, z = steps == 0 ? z0 : z0 + (z1 - z0) * i / steps;
        const bool post = i % 6 == 0 || i == steps;
        for (int y = 1; y <= height; ++y) {
            draft.put(x, y, z, post ? "light_gray_concrete" : "iron_bars");
        }
        if (post) {
            draft.put(x, height + 1, z, "smooth_stone_slab[type=bottom]");
        }
    }
}

void container(const Draft& at, int length, std::uint64_t seed, bool open_end) {
    static constexpr std::array kPaints{"red", "blue", "orange", "green", "light_gray", "cyan", "brown", "yellow", "white", "light_blue"};
    const std::string_view paint = kPaints[static_cast<std::size_t>(seed % kPaints.size())];
    // Ribs: every second column is a slightly different shade of the same colour.
    const BlockId flat = at.id(std::format("{}_concrete", paint)), rib = at.id(std::format("{}_wool", paint));
    for (int x = 0; x < length; ++x) {
        for (int y = 1; y <= 3; ++y) {
            for (int z = 0; z < 3; ++z) {
                const bool end = x == 0 || x == length - 1;
                at.put(x, y, z, end || x % 2 == 0 ? flat : rib);
            }
        }
    }
    if (open_end) {
        at.clear(0, 1, 1, length - 2, 2, 1);
        at.put(length - 2, 1, 1, "barrel[facing=up,open=false]");
    }
}

void winding_stairs(const Draft& at, int top, std::string_view core, std::string_view floor, std::string_view step) {
    at.clear(-2, 1, -2, 2, top, 2);
    at.box(-1, 1, -1, 1, top - 1, 1, core);
    at.box(-1, top, -1, 1, top, 1, floor);
    const auto ring = rectangle_ring(-2, -2, 2, 2);
    const BlockId low = at.id(std::format("{}_slab[type=bottom]", step)), high = at.id(std::format("{}_slab[type=top]", step));
    const int count = static_cast<int>(ring.size()), halves = 2 * top;
    for (int i = 0; i < halves; ++i) {
        const auto [x, z] = ring[static_cast<std::size_t>(i % count)];
        at.put(x, 1 + i / 2, z, i % 2 == 0 ? low : high);
    }
    // The floor closes the opening again wherever nobody on the stairs would hit their head.
    for (int i = 0; i < count; ++i) {
        const int highest = halves - 1 - (halves - 1 + count - i) % count;
        if (halves - highest > 7) {
            at.put(ring[static_cast<std::size_t>(i)].first, top, ring[static_cast<std::size_t>(i)].second, floor);
        }
    }
    for (int y = 5; y < top; y += 8) {
        at.put(-1, y, 0, "sea_lantern");
        at.put(1, y + 4 < top ? y + 4 : y, 0, "sea_lantern");
    }
}

Mix turf(World& world, Climate climate) {
    switch (climate) {
        case Climate::dry: return world.mix({{"sand", 6}, {"smooth_sandstone", 1}, {"coarse_dirt", 1}});
        case Climate::cold: return world.mix({{"snow_block", 9}, {"grass_block[snowy=false]", 1}});
        case Climate::mild: break;
    }
    return world.mix({{"grass_block[snowy=false]", 14}, {"moss_block", 1}});
}

}  // namespace airsea

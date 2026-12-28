// Wonders and other special places: where they lie, and that everything in them can be reached on foot from the road.
// With arguments "SEED X Z" it only looks at the sites of that region, and says more.
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <print>
#include <set>
#include <string>
#include <string_view>

#include "check.hpp"
#include "country/region.hpp"
#include "country/sites.hpp"
#include "country/wonders.hpp"
#include "validate/validate.hpp"

namespace {

bool has(std::string_view state, std::initializer_list<std::string_view> names) {
    return std::ranges::any_of(names, [&](std::string_view name) { return state.starts_with(name) || (name.starts_with("_") && state.contains(name)); });
}

// Things people use. Whoever places one means it to be reached.
bool is_goal(std::string_view state) {
    return has(state, {"minecraft:lectern", "minecraft:chest", "_bed[", "minecraft:crafting_table"}) && !state.contains("part=head");
}

struct Reach {
    int goals = 0, missed = 0, rooms = 0, missed_rooms = 0, highest = 0;
};

Reach look_at(const World& world, const Site& site, const Walker& walker, bool talk) {
    Reach reach;
    const auto& states = world.palette().states();
    std::vector<bool> goal;
    for (const std::string& state : states) {
        goal.push_back(is_goal(state));
    }
    const auto from_here = [&](int x, int y, int z) {
        for (const Dir d : all_dirs) {
            for (int k = -2; k <= 1; ++k) {
                if (walker.reached(x + dx(d), y + k, z + dz(d)) || walker.reached(x + 2 * dx(d), y + k, z + 2 * dz(d))) {
                    return true;
                }
            }
        }
        return false;
    };
    for (int z = site.z0; z <= site.z1; ++z) {
        for (int x = site.x0; x <= site.x1; ++x) {
            int roof = top_y - 1;
            while (roof > bottom_y && world.get(x, roof, z) == air) {
                --roof;
            }
            for (int y = site.ground - 20; y < top_y - 3; ++y) {
                const BlockId id = world.get(x, y, z);
                if (id != air && goal[id]) {
                    ++reach.goals;
                    if (!from_here(x, y, z)) {
                        ++reach.missed;
                        if (talk) {
                            std::println("  cannot reach {} at {} {} {} (in region: {} {})", states[id], x, y, z, x - world.x0(), z - world.z0());
                        }
                    }
                }
                const bool stands = walker.can_stand(x, 2 * (y - bottom_y), z);
                if (walker.reached(x, y, z)) {
                    reach.highest = std::max(reach.highest, y - site.ground);
                }
                if (stands && y < roof) {
                    ++reach.rooms;
                    reach.missed_rooms += walker.reached(x, y, z) ? 0 : 1;
                }
            }
        }
    }
    return reach;
}

Reach visit(const Atlas& atlas, int region_x, int region_z, SiteKind kind, bool talk) {
    const auto world = std::make_unique<World>(region_x, region_z);
    generate_region(*world, atlas, atlas.seed());
    Reach result;
    for (const Site& site : sites_in(atlas, region_x, region_z)) {
        if (!talk && site.kind != kind) {
            continue;
        }
        Walker walker(*world);
        const int rx = static_cast<int>(std::floor(site.road_x)), rz = static_cast<int>(std::floor(site.road_z));
        walker.explore_from(rx, static_cast<int>(site.road_height) + 1, rz);
        result = look_at(*world, site, walker, talk);
        std::println("kind {} in region {},{} ({}..{}, {}..{}, front {}): {} of {} goals missed, {} of {} covered places missed, highest place reached {} above the ground",
                     static_cast<int>(site.kind), region_x, region_z, site.x0 - world->x0(), site.x1 - world->x0(), site.z0 - world->z0(), site.z1 - world->z0(),
                     name_of(site.front), result.missed, result.goals, result.missed_rooms, result.rooms, result.highest);
        if (talk) {
            std::map<int, int> levels;
            for (int z = site.z0; z <= site.z1; ++z) {
                for (int x = site.x0; x <= site.x1; ++x) {
                    bool covered = false;
                    for (int y = top_y - 2; y >= site.ground - 20; --y) {
                        if (covered && walker.can_stand(x, 2 * (y - bottom_y), z) && !walker.reached(x, y, z)) {
                            ++levels[y - site.ground];
                        }
                        covered |= world->get(x, y, z) != air;
                    }
                }
            }
            for (const auto& [level, count] : levels) {
                std::print(" {}:{}", level, count);
            }
            std::println("");
        }
    }
    return result;
}

void wonders_are_rare_and_near() {
    for (const std::uint64_t seed : {1, 7, 12345}) {
        const Atlas atlas(seed), again(seed);
        const auto near = nearest_wonders(atlas, 256, 256, 25), repeat = nearest_wonders(again, 256, 256, 25);
        CHECK(near.size() == repeat.size() && near.size() >= 9);
        std::set<std::pair<int, int>> blocks;
        int close = 0;
        for (std::size_t i = 0; i < near.size() && i < repeat.size(); ++i) {
            const Wonder& w = near[i];
            CHECK(w.kind == repeat[i].kind && w.x == repeat[i].x && w.z == repeat[i].z);
            CHECK(is_wonder(w.kind));
            CHECK(i == 0 || near[i - 1].distance <= w.distance);
            // One to a block of three by three regions.
            CHECK(blocks.emplace(static_cast<int>(std::floor((w.region_x + 1) / 3.0)), static_cast<int>(std::floor((w.region_z + 1) / 3.0))).second);
            close += std::max(std::abs(w.region_x), std::abs(w.region_z)) <= 3 ? 1 : 0;
            const auto site = wonder_of_region(atlas, w.region_x, w.region_z);
            CHECK(site && site->kind == w.kind && !site->by_sea);
        }
        std::println("seed {}: {} wonders within three regions of the capital", seed, close);
        CHECK(close >= 2);
    }
}

void everything_can_be_reached() {
    const Atlas atlas(1);
    // The nearest of every kind that is on offer.
    std::set<SiteKind> wanted;
    for (const SiteKind kind : offered_sites()) {
        if (kind >= SiteKind::space_centre && kind <= SiteKind::tree_village) {
            wanted.insert(kind);
        }
    }
    constexpr int kFarthest = 7;
    for (int ring = 1; ring <= kFarthest; ++ring) {
        for (int rz = -ring; rz <= ring; ++rz) {
            for (int rx = -ring; rx <= ring; ++rx) {
                if (std::max(std::abs(rx), std::abs(rz)) != ring) {
                    continue;
                }
                for (const Site& site : sites_in(atlas, rx, rz)) {
                    if (wanted.erase(site.kind) != 0) {
                        const Reach reach = visit(atlas, rx, rz, site.kind, false);
                        CHECK(reach.goals > 0);
                        CHECK(reach.missed == 0);
                    }
                }
            }
        }
    }
    CHECK(wanted.empty());
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 4) {
        const Atlas atlas(std::stoull(argv[1]));
        visit(atlas, std::stoi(argv[2]), std::stoi(argv[3]), SiteKind::space_centre, true);
        return 0;
    }
    wonders_are_rare_and_near();
    everything_can_be_reached();
}

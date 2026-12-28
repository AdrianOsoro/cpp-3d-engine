#include "app/explore.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <print>
#include <set>
#include <thread>
#include <vector>

#include "country/region.hpp"
#include "net/bridge.hpp"
#include "net/send_grid.hpp"

namespace {

using Region = std::pair<int, int>;

constexpr std::chrono::seconds kIdle{2};  // between looks at a player who has not moved on

const char* kind_of(const Atlas& atlas, Region r) {
    const auto site = atlas.city(r.first, r.second);
    return !site ? "countryside" : site->character == Character::old_town ? "the old capital" : "a modern city";
}

// Regions are sent from north-west to south-east, so bedrock in the last chunk means the whole region arrived.
bool is_built(Bridge& bridge, Region r) {
    const Palette probe = [] {
        Palette p;
        p.add("minecraft:bedrock");
        return p;
    }();
    bridge.define_palette(probe.states());
    constexpr int kChunks = region_size / 16;
    const auto cells = bridge.get_section({(r.first + 1) * kChunks - 1, bottom_y / 16, (r.second + 1) * kChunks - 1});
    return cells[section_cells / 16 - 1] == 1;  // the last cell of the lowest layer
}

}  // namespace

void explore(std::uint64_t seed, const ExploreOptions& options) {
    const Atlas atlas(seed);
    Bridge bridge;
    std::set<Region> built;
    int made = 0;
    bool said_waiting = false;
    while (options.most == 0 || made < options.most) {
        double x = 0, z = 0;
        if (options.around) {
            x = (options.around->first + 0.5) * region_size;
            z = (options.around->second + 0.5) * region_size;
        } else {
            try {
                const PlayerPosition at = bridge.player_position(options.player);
                x = at.x;
                z = at.z;
            } catch (const RequestError&) {
                // Not in the game right now: build round the capital meanwhile.
                x = z = region_size / 2.0;
            }
        }
        const int px = static_cast<int>(std::floor(x / region_size)), pz = static_cast<int>(std::floor(z / region_size));
        std::vector<Region> wanted;
        for (int rx = px - options.reach; rx <= px + options.reach; ++rx) {
            for (int rz = pz - options.reach; rz <= pz + options.reach; ++rz) {
                if (!built.contains({rx, rz})) {
                    wanted.emplace_back(rx, rz);
                }
            }
        }
        const auto distance = [&](Region r) { return std::hypot((r.first + 0.5) * region_size - x, (r.second + 0.5) * region_size - z); };
        std::ranges::sort(wanted, {}, [&](Region r) { return std::pair{distance(r), r}; });
        if (wanted.empty()) {
            if (options.around) {
                return;
            }
            if (!said_waiting) {
                std::println("everything near {} is built; waiting for them to travel (Ctrl+C stops)", options.player);
                said_waiting = true;
            }
            std::this_thread::sleep_for(kIdle);
            continue;
        }
        said_waiting = false;
        const Region next = wanted.front();
        if (is_built(bridge, next)) {
            built.insert(next);
            continue;
        }
        std::println("region {},{}: {}", next.first, next.second, kind_of(atlas, next));
        const auto world = std::make_unique<World>(next.first, next.second);
        generate_region(*world, atlas, seed);
        const BuildResult result = send_grid(bridge, world->palette(), world->grid(), EmptySections::clear);
        std::println("  {:.1f} million blocks in {:.1f} s, slowest tick {:.0f} ms", static_cast<double>(result.blocks_placed) / 1e6,
                     std::chrono::duration<double>(result.elapsed).count(), std::chrono::duration<double, std::milli>(result.slowest_tick).count());
        built.insert(next);
        ++made;
    }
}

#include "app/explore.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <print>
#include <set>
#include <thread>
#include <vector>

#include "app/region_build.hpp"
#include "country/region.hpp"
#include "net/bridge.hpp"

namespace {

using Region = std::pair<int, int>;

constexpr std::chrono::seconds kIdle{2};      // between looks at a player who has not moved on
constexpr std::chrono::seconds kTryAgain{5};  // after the connection was lost
constexpr std::uint16_t kPlayerOffline = 5;   // the plugin's error code

const char* kind_of(const Atlas& atlas, Region r) {
    const auto site = atlas.city(r.first, r.second);
    return !site ? "countryside" : site->character == Character::old_town ? "the old capital" : "a modern city";
}

// Until there is nothing more to do, or the connection breaks.
void build_round(std::uint64_t seed, const Atlas& atlas, const ExploreOptions& options, int& made) {
    Bridge bridge;
    std::set<Region> built;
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
            } catch (const RequestError& error) {
                if (error.code != kPlayerOffline) {
                    throw;
                }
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
        const auto world = std::make_unique<World>(next.first, next.second);
        generate_region(*world, atlas, seed);
        if (options.keep ? is_finished(bridge, *world) : is_up_to_date(bridge, *world)) {
            built.insert(next);
            continue;
        }
        std::println("region {},{}: {}", next.first, next.second, kind_of(atlas, next));
        const BuildResult result = build_region(bridge, *world, arrival_in(*world, atlas));
        std::println("  {:.1f} million blocks in {:.1f} s, slowest tick {:.0f} ms", static_cast<double>(result.blocks_placed) / 1e6,
                     std::chrono::duration<double>(result.elapsed).count(), std::chrono::duration<double, std::milli>(result.slowest_tick).count());
        built.insert(next);
        ++made;
    }
}

}  // namespace

void explore(std::uint64_t seed, const ExploreOptions& options) {
    const Atlas atlas(seed);
    int made = 0;
    while (true) {
        try {
            build_round(seed, atlas, options, made);
            return;
        } catch (const ConnectionError& error) {
            if (options.around) {
                throw;  // a single job, whose failure somebody waits to hear of
            }
            std::println(stderr, "no connection: {}", error.what());
        }
        // The server may have been restarted, even with an older copy of the world, so look at every region afresh.
        std::println("trying again in {} seconds", kTryAgain.count());
        std::this_thread::sleep_for(kTryAgain);
    }
}

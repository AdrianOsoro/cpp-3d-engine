// People who cross the streets by Flinders Street Station are never touched by a vehicle that moves: with many seeds, and
// with regions that arrive late, as they do on a busy computer. Nothing here depends on real time. Needs the map's tiles.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <print>
#include <thread>
#include <vector>

#include "check.hpp"
#include "life/life.hpp"
#include "life/real_roads.hpp"

namespace {

const std::vector<RegionKey> kRegions{{0, -1}, {0, 0}, {-1, -1}, {-1, 0}};

struct Outcome {
    int looks = 0, crossed = 0, run_over = 0, vehicles = 0;
};

// The regions are known to the player's server one after the other, each so many steps after the one before.
Outcome watch(const std::shared_ptr<const RealRoads>& roads, std::uint64_t seed, int late, const Spot& at, int steps) {
    Life life(seed, Limits{}, roads);
    Answers answers;
    Outcome out;
    int step = 0;
    const auto known = [&](double x, double z) {
        const auto place = std::ranges::find(kRegions, region_of(x, z)) - kRegions.begin();
        return place < std::ssize(kRegions) && step >= late * static_cast<int>(place);
    };
    for (int waited = 0; step < steps;) {
        // First all plans, so that how fast this computer makes them changes nothing.
        const bool ready = std::ranges::all_of(kRegions, [&](const RegionKey& r) { return life.network().has(r); });
        if (!ready) {
            CHECK(++waited < 6000);
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        answers.viewers.clear();
        if (ready) {
            answers.viewers = {{"Watcher", at, 0, 0}};
        } else {
            for (const double ox : {-30, 30}) {
                for (const double oz : {-30, 30}) {
                    answers.viewers.push_back({"Waiting" + std::to_string(ox + 2 * oz), {ox, at.y, oz}, 0, 0});
                }
            }
        }
        const Orders orders = life.step(answers);
        answers = {};
        for (const GroundQuestion& q : orders.questions) {
            answers.grounds.push_back(ready && known(q.x, q.z) ? Ground{GroundKind::ground, static_cast<float>(q.y), 0, true, "gray_concrete"} : Ground{});
        }
        answers.models.assign(orders.models.size(), true);
        answers.mobs.assign(orders.mobs.size(), true);
        answers.steps.assign(orders.steps.size(), true);
        if (!ready) {
            continue;
        }
        ++step;
        out.vehicles = std::max(out.vehicles, static_cast<int>(life.traffic().vehicles().size()));
        for (const Passerby& w : life.walkers()) {
            const bool crossing = life.walkways().all()[static_cast<std::size_t>(w.way)].crossing;
            const Body me{w.pose.at, w.pose.along_x, w.pose.along_z, 0, 0.4, 0.4};
            ++out.looks;
            out.crossed += crossing ? 1 : 0;
            for (const Vehicle& v : life.traffic().vehicles()) {
                const Bodies its = life.traffic().bodies(v);
                if (v.speed > 0.3 && (touch(its.vehicle, me) || (its.trailer && touch(*its.trailer, me))) && ++out.run_over <= 2) {
                    std::println("    at {:.1f} s {} at {:.1f} {:.1f} is touched by vehicle {} at {:.1f} m/s, {:.1f} long, heading {:.2f} {:.2f}; on a crossing: {}", step * 0.1, w.id, w.pose.at.x, w.pose.at.z, v.id, v.speed, its.vehicle.length, its.vehicle.along_x,
                                 its.vehicle.along_z, crossing);
                }
            }
        }
    }
    return out;
}

}  // namespace

int main() {
    const char* folder = std::getenv("TILES");
    const std::filesystem::path tiles = folder != nullptr ? std::filesystem::path(folder) : std::filesystem::path(PROJECT_DIR) / "data/tiles";
    const auto roads = std::make_shared<const RealRoads>(tiles);
    if (!std::ranges::all_of(kRegions, [&](const RegionKey& r) { return roads->has(r); })) {
        constexpr int kSkipped = 77;  // SKIP_RETURN_CODE in CMakeLists.txt
        std::println("SKIPPED: no true tiles in {}", tiles.string());
        return kSkipped;
    }
    Outcome all;
    for (const std::uint64_t seed : {1, 2, 3, 4, 5, 6, 7, 8}) {
        for (const int late : {0, 170}) {
            const Outcome one = watch(roads, seed, late, {8, 10, -35}, 2400);
            std::println("seed {}, regions {:.0f} s after each other: {} looks at people, {} of them on a crossing, at most {} vehicles; touched by a moving one {} times", seed, late * 0.1, one.looks, one.crossed, one.vehicles, one.run_over);
            all.looks += one.looks;
            all.crossed += one.crossed;
            all.run_over += one.run_over;
        }
    }
    std::println("{} looks, {} on a crossing, touched {} times", all.looks, all.crossed, all.run_over);
    CHECK(all.crossed > 1000);
    CHECK(all.run_over == 0);
    std::println("crossing_life_test passed");
}

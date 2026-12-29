// How long creatures take in a true world: engine_creatures_bench FILE,FILE... [COUNT,COUNT...] [SECONDS] [THREADS,THREADS...]
// They start on the ground or a roof and walk about. Afterwards it looks whether anybody stands in a wall or in somebody else, and whether
// 1, 4 and 16 threads have come to the same end.
#include <algorithm>
#include <ctime>
#include <filesystem>
#include <memory>
#include <print>
#include <span>
#include <sstream>
#include <string>
#include <vector>

#include "engine/adapter/replica.hpp"
#include "engine/adapter/replica_play.hpp"
#include "engine/creatures/creatures.hpp"
#include "engine/physics/ray.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tools/arguments.hpp"

using namespace engine;

namespace {

constexpr double kBudget = 2;  // ms a step, of the 16.7 that a frame has

bool run(const Region& world, const CellMap& map, const SolidTable& solids, std::size_t count, double seconds, std::span<const double> all_threads) {
    const Int3 size = world.high - world.low;
    std::vector<Spot> first;
    bool good = true;
    for (const double threads : all_threads) {
        Jobs jobs(static_cast<unsigned>(threads));
        Things things;
        Creatures creatures(things, jobs, {.farthest = 1e9});
        Ground ground(map, solids);
        Dice dice;
        while (creatures.size() < count) {
            const double x = world.low.x + 1 + dice.next(static_cast<std::uint32_t>(size.x - 2) * 16) / 16.0, z = world.low.z + 1 + dice.next(static_cast<std::uint32_t>(size.z - 2) * 16) / 16.0;
            if (const auto below = look_along(ground, {x, static_cast<double>(world.high.y), z}, {0, -1, 0}, size.y + 1.0)) {
                creatures.make({x, below->at.y, z}, static_cast<float>(dice.next(628)) / 100, dice.next(1'000'000) + 1);
            }
        }
        Body player;
        player.at = spot_of({world.low.x + size.x / 2.0, world.high.y + 100.0, world.low.z + size.z / 2.0});
        for (int i = 0; i < 180; ++i) {  // those that came down in one another step apart first
            creatures.step(map, solids, player);
        }
        std::vector<double> times;
        const std::clock_t began = std::clock();  // of all threads together: on a busy machine this tells more than the time that passed
        for (int i = 0; i < static_cast<int>(seconds * 60); ++i) {
            const Stopwatch watch;
            creatures.step(map, solids, player);
            times.push_back(watch.milliseconds());
        }
        const double worked = static_cast<double>(std::clock() - began) / CLOCKS_PER_SEC * 1000 / static_cast<double>(times.size());
        std::ranges::sort(times);
        std::vector<Spot> ends;
        std::size_t walled = 0, touching = 0, knowing = 0;
        NearGrid grid(4);
        grid.rebuild<Walker>(things, jobs);
        things.each<const Walker>([&](Thing self, const Walker& walker) {
            const Span3 box = walker.body.box();
            walled += is_free(ground, box) ? 0U : 1U;
            knowing += walker.body.around.revision != 0 ? 1U : 0U;
            grid.each_within(place_of(walker.body.at), 2.5, [&](const NearGrid::Entry& entry, double) {
                const Span3 other = things.get<Walker>(entry.thing)->body.box();
                bool shares = entry.thing != self;
                for (std::size_t i = 0; i < 3; ++i) {
                    shares = shares && box.low[i] < other.high[i] && other.low[i] < box.high[i];
                }
                touching += shares ? 1U : 0U;
            });
            ends.push_back(walker.body.at);
        });
        first = first.empty() ? ends : first;
        const double middle = times[times.size() / 2], slow = times[times.size() * 99 / 100];
        good = good && ends == first && walled == 0;
        std::println("{} creatures, {:2} threads: {:.2f} ms for the quickest tenth of the steps, {:.2f} ms for half, {:.2f} ms for 99 %, {:.2f} ms at worst, {:.2f} ms of work on average; budget {} ms {}; {} remember what is round them, {} in a wall, {} in one another; {}", count, jobs.threads(), times[times.size() / 10], middle, slow, times.back(), worked, kBudget,
                     slow <= kBudget ? "kept" : "NOT kept", knowing, walled, touching / 2, ends == first ? "the same as on one thread" : "NOT the same as on one thread");
    }
    return good;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::println(stderr, "engine_creatures_bench FILE,FILE... [COUNT,COUNT...] [SECONDS] [THREADS,THREADS...]");
        return 2;
    }
    std::vector<Region> regions;
    std::istringstream files(argv[1]);
    for (std::string file; std::getline(files, file, ',');) {
        regions.push_back(load_region(file));
    }
    const Region world = join_regions(regions);
    regions.clear();
    replica::Appearance appearance(std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    const SolidTable solids(appearance.looks_of(world.names), replica::feels_of(world.names));
    CellMap map;
    map.add(std::make_shared<const ReadyColumns>(world.box(), world.sections));
    bool good = true;
    for (const double count : tools::numbers(argc > 2 ? argv[2] : "1000,10000")) {
        good = run(world, map, solids, static_cast<std::size_t>(count), argc > 3 ? std::stod(argv[3]) : 20, tools::numbers(argc > 4 ? argv[4] : "1,4,16")) && good;
    }
    return good ? 0 : 1;
}

// How long it takes to find long ways in a true world: engine_ways_bench FILE,FILE... [WAYS] [METRES]
// From one street to another at least so far away: through the cells, over cubes that nobody knows yet, and over the same ones again. Then as in a game:
// how long the slowest step of the world takes while many ask at once.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <print>
#include <sstream>
#include <string>
#include <vector>

#include "engine/adapter/replica.hpp"
#include "engine/adapter/replica_play.hpp"
#include "engine/physics/ray.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tools/arguments.hpp"
#include "engine/ways/way_requests.hpp"

using namespace engine;

namespace {

struct Wanted {
    Standing from, to;
    float flat = -1;  // what the best way costs, if there is one
};

std::vector<Wanted> wishes(const Region& world, Ground& ground, std::size_t count, double far) {
    const Int3 size = world.high - world.low;
    Dice dice;
    CellSteps steps(ground, {});
    const auto street = [&]() -> Standing {  // not a roof
        while (true) {
            const double x = world.low.x + 1.5 + dice.next(static_cast<std::uint32_t>(size.x - 2)), z = world.low.z + 1.5 + dice.next(static_cast<std::uint32_t>(size.z - 2));
            const auto below = look_along(ground, {x, static_cast<double>(world.high.y), z}, {0, -1, 0}, size.y + 1.0);
            if (const auto there = below && below->at.y < world.low.y + 74 ? steps.standing({x, below->at.y, z}) : std::nullopt) {
                return *there;
            }
        }
    };
    std::vector<Wanted> all;
    while (all.size() < count) {
        const Standing from = street(), to = street();
        if (std::hypot(from.x - to.x, from.z - to.z) >= far) {
            all.push_back({from, to});
        }
    }
    return all;
}

void line(const char* what, std::vector<double> times, const std::string& more) {
    std::ranges::sort(times);
    std::println("{:<34} {:8.3f} ms for half of them, {:8.3f} ms at worst; {}", what, times[times.size() / 2], times.back(), more);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::println(stderr, "engine_ways_bench FILE,FILE... [WAYS] [METRES]");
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
    Ground ground(map, solids);
    std::vector<Wanted> all = wishes(world, ground, argc > 2 ? std::stoul(argv[2]) : 100, argc > 3 ? std::stod(argv[3]) : 300);

    std::vector<double> times;
    std::size_t places = 0;
    WayFinder flat;
    for (Wanted& one : all) {
        const Stopwatch watch;
        flat.begin(ground, {}, place_of(one.from), place_of(one.to));
        const bool there = flat.go_on(ground, SIZE_MAX) == SearchEnd::there;
        times.push_back(watch.milliseconds());
        places += flat.looked_at();
        one.flat = there ? flat.way(ground).costs : -1;
    }
    line("through the cells", times, std::format("{} places looked at for each", places / all.size()));

    FarMap far({});
    Jobs jobs(1);
    bool good = true;
    for (const char* what : {"over the cubes, each new at first", "the same once more"}) {
        times.clear(), places = 0;
        double longer = 0;
        std::size_t found = 0;
        for (const Wanted& one : all) {
            const Stopwatch watch;
            FarFinder finder;
            far.keep_up(map);
            finder.begin(one.from, one.to, true);
            for (finder.go_on(far, SIZE_MAX); finder.state() == FarFinder::State::waits; finder.go_on(far, SIZE_MAX)) {
                far.learn(jobs, map, solids, {&finder.wish(), 1}, SIZE_MAX / 2);
            }
            times.push_back(watch.milliseconds());
            places += finder.looked_at();
            const bool there = finder.state() == FarFinder::State::there;
            good = good && there == (one.flat >= 0);
            if (there && one.flat > 0) {
                ++found, longer += finder.way().back().costs / one.flat - 1;
            }
        }
        line(what, times, std::format("{} places, {} ways, {:.1f} % longer than the best", places / all.size(), found, 100 * longer / static_cast<double>(std::max<std::size_t>(found, 1))));
    }
    std::println("{} cubes known, {:.1f} MB; {}", far.cubes(), static_cast<double>(far.bytes()) / 1e6, good ? "a way wherever the cells have one" : "NOT the same as the cells");

    for (const unsigned threads : {1U, 4U}) {
        Jobs many(threads);
        WayRequests requests;
        std::vector<WayTicket> tickets;
        tickets.reserve(all.size());
        for (const Wanted& one : all) {
            tickets.push_back(requests.ask({}, place_of(one.from), place_of(one.to)));
        }
        times.clear();
        while (std::ranges::any_of(tickets, [&](WayTicket ticket) { return requests.waits(ticket); })) {
            const Stopwatch watch;
            requests.step(many, map, solids);
            times.push_back(watch.milliseconds());
        }
        line(threads == 1 ? "a step while all ask, 1 thread" : "a step while all ask, 4 threads", times, std::format("all have the first part of their way after {} steps", times.size()));
    }
    return good ? 0 : 1;
}

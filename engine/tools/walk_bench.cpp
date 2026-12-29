// How long single cells, rays and crowds take in a true world: engine_walk_bench FILE,FILE... [WALKERS] [SECONDS]
// Afterwards it looks where everybody is: nobody may be in a wall, or below the land.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <print>
#include <sstream>
#include <string>
#include <vector>

#include "engine/adapter/replica.hpp"
#include "engine/physics/ray.hpp"
#include "engine/physics/walker.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tools/arguments.hpp"

using namespace engine;

namespace {

constexpr float kStep = 1.0F / 60;

void cells(const Region& world, const CellMap& map) {
    const Int3 size = world.high - world.low;
    Dice dice;
    std::vector<Int3> anywhere(1'000'000), beside(1'000'000);
    Int3 at;
    for (std::size_t i = 0; i < anywhere.size(); ++i) {
        const auto along = [&](int count) { return static_cast<int>(dice.next(static_cast<std::uint32_t>(count))); };
        anywhere[i] = world.low + Int3{along(size.x), along(size.y), along(size.z)};
        // As a body asks: the 3 x 3 x 4 cells round a place near the ground.
        at = i % 36 == 0 ? world.low + Int3{along(size.x - 3), 48 + along(40), along(size.z - 3)} : at;
        beside[i] = at + Int3{static_cast<int>(i % 3), static_cast<int>(i % 36 / 9), static_cast<int>(i % 9 / 3)};
    }
    std::uint64_t sum = 0;
    const auto ask = [&](const std::vector<Int3>& places) {
        return tools::best_ms(5, [&] {
            CellReader reader(map);
            for (const Int3 place : places) {
                sum += reader.at(place);
            }
        });
    };
    const double random = ask(anywhere), near = ask(beside);
    // What it would cost to unpack the section first.
    Cells unpacked;
    const Box3 box = world.box();
    const double unpacking = tools::best_ms(3, [&] {
        for (std::size_t i = 0; i < 2000; ++i) {
            world.sections[box.index(floor_div(beside[i * 36], kSectionEdge))].unpack(unpacked);
            sum += unpacked[i];
        }
    });
    std::println("one cell: {:.1f} ns anywhere, {:.1f} ns beside the last one; unpacking its section first {:.0f} ns (sum {})", random, near, unpacking * 1e6 / 2000, sum);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::println(stderr, "engine_walk_bench FILE,FILE... [WALKERS] [SECONDS]");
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
    std::shared_ptr<const ReadyColumns> columns;
    const double making = tools::best_ms(5, [&] { columns = std::make_shared<const ReadyColumns>(world.box(), world.sections); });
    const double adding = tools::best_ms(5, [&] { map.add(columns); });
    std::size_t packed = 0;
    for (const PackedSection& section : world.sections) {
        packed += section.bytes().size();
    }
    std::println("columns of {} sections made ready in {:.2f} ms, added to a map in {:.3f} ms; they take {:.2f} MB beside {:.1f} MB of packed cells", world.sections.size(), making, adding, static_cast<double>(columns->bytes()) / 1e6,
                 static_cast<double>(packed) / 1e6);
    cells(world, map);

    // Everybody starts on the ground or a roof, wherever a line from the sky first meets something.
    const std::size_t walkers = argc > 2 ? static_cast<std::size_t>(std::stoul(argv[2])) : 10000;
    const double seconds = argc > 3 ? std::stod(argv[3]) : 60;
    Dice dice;
    Ground ground(map, solids);
    std::vector<Walker> start(walkers);
    const Int3 size = world.high - world.low;
    double looked = 0;
    for (Walker& walker : start) {
        const double x = world.low.x + 1 + dice.next(static_cast<std::uint32_t>(size.x - 2) * 16) / 16.0, z = world.low.z + 1 + dice.next(static_cast<std::uint32_t>(size.z - 2) * 16) / 16.0;
        const Stopwatch watch;
        const auto below = look_along(ground, {x, static_cast<double>(world.high.y), z}, {0, -1, 0}, size.y + 1.0);
        looked += watch.milliseconds();
        walker.body.at = spot_of({x, below ? below->at.y + 1 : world.high.y, z});
        walker.yaw = static_cast<float>(dice.next(628)) / 100;
    }
    std::println("a ray from the sky to the ground: {:.2f} us on average", looked * 1000 / static_cast<double>(walkers));
    const double across = tools::best_ms(3, [&] {
        for (std::size_t i = 0; i < 10000; ++i) {
            const Walker& walker = start[i % walkers];
            look_along(ground, walker.eye().at, walker.eye().forward(), 100);
        }
    });
    std::println("a ray from someone's eye, up to 100 m: {:.2f} us on average", across / 10);

    std::vector<Spot> first;
    bool good = true;
    for (const unsigned threads : {1U, 4U, 0U}) {
        Jobs jobs(threads);
        std::vector<Walker> crowd = start;
        std::vector<Wishes> wishes(walkers);
        Dice own;
        double all = 0, worst = 0;
        std::size_t steps = 0, walled = 0;
        for (double passed = 0; passed < seconds; passed += static_cast<double>(kStep), ++steps) {
            for (std::size_t i = 0; i < walkers; ++i) {
                // Straight on until something is in the way; one in eight runs, one in eight crouches, some jump.
                wishes[i] = {.forward = 1, .turn_right = crowd[i].body.blocked ? 0.2F : 0, .jump = own.next(200) == 0, .crouch = i % 8 == 1, .run = i % 8 == 0};
            }
            const Stopwatch watch;
            step_walkers(jobs, map, solids, crowd, wishes, {}, {}, kStep);
            const double took = watch.milliseconds();
            all += took;
            worst = std::max(worst, took);
        }
        std::size_t moved = 0, low = 0, grounded = 0;
        std::vector<Spot> ends;
        for (std::size_t i = 0; i < walkers; ++i) {
            const Place a = place_of(start[i].body.at), b = place_of(crowd[i].body.at);
            moved += std::hypot(a.x - b.x, a.z - b.z) > 2 ? 1 : 0;
            walled += is_free(ground, crowd[i].body.box()) ? 0 : 1;
            low += b.y < world.low.y ? 1 : 0;
            grounded += crowd[i].body.on_ground ? 1 : 0;
            ends.push_back(crowd[i].body.at);
        }
        first = first.empty() ? ends : first;
        good = good && walled == 0 && low == 0 && ends == first;
        std::println("{} walkers on {} threads: {:.2f} ms a step on average, {:.2f} at worst, {} steps; {} got further than 2 m, {} stand, {} in a wall, {} below the land, {}", walkers, jobs.threads(),
                     all / static_cast<double>(steps), worst, steps, moved, grounded, walled, low, ends == first ? "the same as on one thread" : "NOT the same as on one thread");
    }
    return good ? 0 : 1;
}

// How long single cells, rays, hands and crowds take in a true world: engine_walk_bench FILE,FILE... [WALKERS] [SECONDS]
// Afterwards it looks where everybody is: nobody may be in a wall, or below the land.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <numeric>
#include <print>
#include <span>
#include <sstream>
#include <string>
#include <vector>

#include "engine/adapter/replica.hpp"
#include "engine/adapter/replica_play.hpp"
#include "engine/hands/hands.hpp"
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

// One player's hands at every kind of work, a step at a time, with a crowd round them. True if a step stays within its budget.
bool hands(const CellMap& map, const SolidTable& solids, std::span<const std::string> names, std::span<const Walker> places) {
    constexpr double kBudget = 0.1;  // ms a step, of the 16.7 that a frame has
    const HandTable table = replica::hands_of(names);
    std::vector<CellId> held;
    for (std::size_t id = 0; id < names.size(); ++id) {
        if (table.kinds[id].held == id) {
            held.push_back(static_cast<CellId>(id));
        }
    }
    bool good = true;
    for (const std::size_t crowd : {std::size_t{0}, std::size_t{100}}) {
        Dice dice;
        Hands with;
        Deed deed;
        std::vector<double> times;
        std::size_t deeds = 0, seen = 0;
        for (std::size_t i = 0; i < 200'000; ++i) {
            Walker walker = places[i % places.size()];
            walker.yaw = static_cast<float>(dice.next(628)) / 100;
            walker.pitch = -static_cast<float>(dice.next(150)) / 100;
            std::vector<Body> others(crowd, walker.body);
            for (Body& other : others) {
                other.at[0] += static_cast<Grains>(dice.next(8 * 65536)) - 4 * 65536;
                other.at[2] += static_cast<Grains>(dice.next(8 * 65536)) - 4 * 65536;
            }
            with.row.fill(held[dice.next(static_cast<std::uint32_t>(held.size()))]);
            with.used = with.picked = false;
            with.wait = 0;
            // Placing in most steps, which is the dearest; else the last blow at a cell, or picking.
            const std::uint32_t what = dice.next(10);
            const Wishes wishes{.strike = what == 0, .use = what > 1, .pick = what == 1};
            const Reach reach{.strike = kStep};
            const Stopwatch watch;
            Ground ground(map, solids);
            step_hands(ground, table, with, walker, others, wishes, reach, kStep, deed);
            times.push_back(watch.milliseconds());
            deeds += deed.empty() ? 0 : 1;
            seen += with.seen ? 1 : 0;
        }
        std::ranges::sort(times);
        const double all = std::accumulate(times.begin(), times.end(), 0.0), mean = all / static_cast<double>(times.size()), slow = times[times.size() / 1000 * 999];
        good = good && slow < kBudget;
        std::println("hands with {} bodies near: {:.2f} us a step on average, {:.2f} us for all but one in a thousand, {:.1f} us at worst; {} steps saw something, {} deeds; the budget is {:.0f} us: {}", crowd, mean * 1000,
                     slow * 1000, times.back() * 1000, seen, deeds, kBudget * 1000, slow < kBudget ? "kept" : "NOT kept");
    }
    return good;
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
    Region world = join_regions(regions);
    regions.clear();
    // With all that the blocks can become, as a loader gives it out.
    const std::vector<std::string> more = replica::forms_of_all(world.names);
    world.names.insert(world.names.end(), more.begin(), more.end());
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
    bool good = hands(map, solids, world.names, start);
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

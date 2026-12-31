// Long ways, over cubes instead of cells: there is one exactly when there is one through the cells, it is hardly longer, what changes in the land is noticed,
// and a walker gets to its end without stopping on the way.
#include "engine/ways/far_map.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tests/small_world.hpp"
#include "engine/ways/journey.hpp"
#include "engine/ways/way_requests.hpp"

using namespace small_world;

namespace {

constexpr float kStep = 1.0F / 60;
constexpr int kHalf = 96;  // metres

World plain() {
    World world({-3, -1, -3}, {6, 2, 6});
    world.fill({-kHalf, -1, -kHalf}, {kHalf - 1, -1, kHalf - 1}, stone);
    return world;
}

// Walls with few gaps, terraces that one can fall off but not climb, and things lying about.
World maze(Dice& dice) {
    World world = plain();
    const auto any = [&](int below) { return static_cast<int>(dice.next(static_cast<std::uint32_t>(below))); };
    for (int i = 0; i < 60; ++i) {
        const int x = any(2 * kHalf) - kHalf, z = any(2 * kHalf) - kHalf, length = 10 + any(60), high = 1 + any(3);
        const bool along_x = any(2) == 0;
        world.fill({x, 0, z}, {std::min(x + (along_x ? length : 0), kHalf - 1), high - 1, std::min(z + (along_x ? 0 : length), kHalf - 1)}, stone);
    }
    for (int i = 0; i < 40; ++i) {
        const int x = any(2 * kHalf - 20) - kHalf, z = any(2 * kHalf - 20) - kHalf, high = 1 + any(3), wide = 6 + any(14);
        world.fill({x, 0, z}, {x + wide, high - 1, z + wide}, stone);
        if (any(3) == 0) {
            for (int up = 0; up < high; ++up) {
                world.at({x + 3 - high + up, up, z + 2}) = stairs;
            }
        }
    }
    for (int i = 0; i < 3000; ++i) {
        world.at({any(2 * kHalf) - kHalf, 0, any(2 * kHalf) - kHalf}) = std::array<CellId, 5>{stone, slab, fence, stairs, grass}[dice.next(5)];
    }
    return world;
}

// On whatever is highest there.
std::optional<Standing> anywhere(Ground& ground, Dice& dice) {
    CellSteps steps(ground, {});
    const auto along = [&] { return static_cast<double>(dice.next(2 * kHalf)) - kHalf + 0.5; };
    const double x = along(), z = along();
    for (int y = 4; y >= 0; --y) {
        if (const std::optional<Standing> there = steps.standing({x, static_cast<double>(y), z})) {
            return there;
        }
    }
    return std::nullopt;
}

struct Far {
    FarFinder finder;
    std::size_t learned = 0;
};
Far go_far(FarMap& map, const World& world, Jobs& jobs, const Standing& from, const Standing& to, std::size_t places = SIZE_MAX / 2) {
    Far far;
    map.keep_up(world.map);
    far.finder.begin(from, to, true);
    while (true) {
        far.finder.go_on(map, SIZE_MAX);
        if (far.finder.state() != FarFinder::State::waits) {
            return far;
        }
        const FarMap::Wish wish = far.finder.wish();
        far.learned += map.learn(jobs, world.map, world.table, {&wish, 1}, places);
    }
}

void as_through_the_cells() {
    Dice dice;
    Jobs jobs(1);
    int ways = 0, none = 0;
    double longer = 0, worst = 0;
    std::size_t cells = 0, cubes = 0;
    for (int k = 0; k < 12; ++k) {
        World world = maze(dice);
        world.pack();
        Ground ground(world.map, world.table);
        FarMap map({}, k % 2 == 0 ? 256 : 4);  // the second has to forget its steps again and again
        for (int i = 0; i < 40; ++i) {
            const std::optional<Standing> from = anywhere(ground, dice), to = anywhere(ground, dice);
            if (!from || !to) {
                continue;
            }
            WayFinder flat;
            CHECK(flat.begin(ground, {}, place_of(*from), place_of(*to)));
            const bool there = flat.go_on(ground, SIZE_MAX) == SearchEnd::there;
            const Far far = go_far(map, world, jobs, *from, *to, i % 3 == 0 ? 100 : SIZE_MAX / 2);
            CHECK((far.finder.state() == FarFinder::State::there) == there);
            if (!there) {
                ++none;
                continue;
            }
            ++ways, cells += flat.looked_at(), cubes += far.finder.looked_at();
            const float best = flat.way(ground).costs, mine = far.finder.way().back().costs;
            CHECK(mine >= best * 0.999F - 0.01F);
            if (best > 30) {
                longer += mine / best - 1, worst = std::max(worst, static_cast<double>(mine / best - 1));
            }
        }
    }
    std::printf("%d ways and %d times none, as through the cells; %.1f%% longer on average, %.1f%% at worst; %zu places looked at instead of %zu\n", ways, none, 100 * longer / ways, 100 * worst,
                cubes / static_cast<std::size_t>(ways), cells / static_cast<std::size_t>(ways));
    CHECK(ways > 200 && none > 20 && longer / ways < 0.08);
}

// One changed section: what lies about it is learned anew, all else is still known.
void what_changes() {
    World world = plain();
    world.fill({0, 0, -kHalf}, {0, 3, kHalf - 1}, stone);
    world.fill({0, 0, 70}, {0, 3, 71}, air);  // the only door
    world.pack();
    Jobs jobs(2);
    FarMap map({});
    const Standing from{-80, -80, 0}, to{80, -80, 0};
    const Far first = go_far(map, world, jobs, from, to), again = go_far(map, world, jobs, from, to);
    CHECK(first.finder.state() == FarFinder::State::there && first.finder.way().back().costs > 300 && first.learned > 5000 && again.learned == 0);

    std::deque<PackedSection> kept;  // the map only looks at them
    const auto change = [&](Int3 low, Int3 high, CellId id) {
        world.fill(low, high, id);
        const Int3 section = floor_div(low, kSectionEdge);
        kept.push_back(PackedSection::pack(world.cells[world.box.index(section)]));
        CHECK(world.map.replace(section, kept.back()));
    };
    change({0, 0, -70}, {0, 3, -69}, air);  // another door, near
    const Far shorter = go_far(map, world, jobs, from, to);
    CHECK(shorter.finder.way().back().costs < 180 && shorter.learned > 0 && shorter.learned < first.learned);
    change({0, 0, -70}, {0, 3, -69}, stone);
    CHECK(std::abs(go_far(map, world, jobs, from, to).finder.way().back().costs - first.finder.way().back().costs) < 0.01F);
    change({0, 0, 70}, {0, 3, 71}, stone);
    CHECK(go_far(map, world, jobs, from, to).finder.state() == FarFinder::State::nowhere);
}

// Several who go far, on one thread and on four: the same ways in the same steps.
void many_at_once() {
    Dice dice;
    World world = maze(dice);
    world.pack();
    std::vector<std::pair<Place, Place>> wanted;
    for (int i = 0; i < 40; ++i) {
        const auto along = [&] { return static_cast<double>(dice.next(2 * kHalf)) - kHalf + 0.5; };
        const double a = along(), b = along(), c = along(), d = along();
        wanted.push_back({{a, 0, b}, {c, 0, d}});
    }
    std::vector<std::vector<Way>> all;
    std::vector<int> when;
    for (const unsigned threads : {1U, 4U}) {
        Jobs jobs(threads);
        WayRequests requests;
        std::vector<WayTicket> tickets;
        for (const auto& [from, to] : wanted) {
            tickets.push_back(requests.ask({}, from, to));
        }
        std::vector<Way> ways(wanted.size());
        std::size_t got = 0;
        int steps = 0;
        for (; got < wanted.size() && steps < 10000; ++steps) {
            requests.step(jobs, world.map, world.table);
            for (std::size_t i = 0; i < tickets.size(); ++i) {
                if (std::optional<Way> way = requests.take(tickets[i])) {
                    ways[i] = std::move(*way), ++got;
                }
            }
        }
        CHECK(got == wanted.size() && requests.maps().size() == 1);
        all.push_back(std::move(ways)), when.push_back(steps);
    }
    CHECK(when[0] == when[1]);
    int in_parts = 0;
    for (std::size_t i = 0; i < wanted.size(); ++i) {
        const Way &one = all[0][i], &four = all[1][i];
        in_parts += one.goes_on ? 1 : 0;
        CHECK(one.costs == four.costs && one.goes_on == four.goes_on && one.arrives == four.arrives && one.points.size() == four.points.size());
    }
    CHECK(in_parts > 10);
    std::printf("40 ways, %d of them in parts, after %d steps\n", in_parts, when[0]);
}

// On its own legs through three mazes, from one end to the other. It never stands still where one part of the way ends and the next begins.
void journeys() {
    Dice dice;
    Jobs jobs(2);
    int arrived = 0, tried = 0;
    for (int k = 0; k < 3; ++k) {
        World world = maze(dice);
        world.pack();
        WayRequests requests;
        Ground ground(world.map, world.table);
        for (int i = 0; i < 4; ++i) {
            const auto along = [&] { return static_cast<double>(dice.next(2 * kHalf)) - kHalf + 0.5; };
            const Place from{-kHalf + 1.5, 0, along()}, to{kHalf - 1.5, 0, along()};
            CellSteps steps(ground, {});
            const std::optional<Standing> start = steps.standing(from), end = steps.standing(to);
            if (!start || !end || !find_way(ground, {}, from, to, SIZE_MAX).arrives) {
                continue;
            }
            ++tried;
            Walker walker;
            walker.body.at = spot_of(place_of(*start));
            Journey journey({}, place_of(*end));
            int waited = 0;
            for (int step = 0; step < 60 * 180 && journey.state() != Journey::State::arrived && journey.state() != Journey::State::cannot; ++step) {
                requests.step(jobs, world.map, world.table);
                const Wishes wishes = journey.step(requests, ground, walker);
                waited += step > 600 && journey.state() == Journey::State::looking ? 1 : 0;
                turn(walker, wishes);
                step_walker(ground, walker, wishes, {}, {}, kStep);
            }
            CHECK(journey.state() == Journey::State::arrived);
            CHECK(journey.times_asked() >= 3 && waited < 30);
            arrived += journey.state() == Journey::State::arrived ? 1 : 0;
        }
    }
    std::printf("%d of %d walkers got to the other end\n", arrived, tried);
    CHECK(tried >= 6);
}

}  // namespace

int main() {
    as_through_the_cells();
    what_changes();
    many_at_once();
    journeys();
}

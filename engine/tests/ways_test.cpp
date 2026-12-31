// Finding a way through cells: it is the best there is, a walker on its own legs gets to the end of it, and many can ask at once.
#include "engine/ways/way.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tests/small_world.hpp"
#include "engine/ways/journey.hpp"
#include "engine/ways/way_requests.hpp"

using namespace small_world;

namespace {

constexpr float kStep = 1.0F / 60;

World meadow() {
    World world;
    world.fill({-32, -1, -32}, {31, -1, 31}, stone);
    return world;
}

// Lets a walker go there on its own legs. How many steps it took, or 0 if it did not get there.
int walked(World& world, const Way& way, const Pace& pace = {}) {
    Ground ground(world.map, world.table);
    Walker walker;
    walker.body.at = spot_of(way.points.front().at);
    OnTheWay on;
    for (int i = 1; i < 60 * 120 && !on.stuck(); ++i) {
        const Wishes wishes = wishes_along(way, on, walker);
        if (on.done(way)) {
            return i;
        }
        turn(walker, wishes);
        step_walker(ground, walker, wishes, pace, {}, kStep);
    }
    const Place at = place_of(walker.body.at), to = way.points[std::min(on.next, way.points.size() - 1)].at;
    std::printf("stuck at %.2f %.2f %.2f on the way to point %zu of %zu, %.2f %.2f %.2f\n", at.x, at.y, at.z, on.next, way.points.size(), to.x, to.y, to.z);
    return 0;
}

Way go(World& world, Place from, Place to, const Legs& legs = {}) {
    world.pack();
    Ground ground(world.map, world.table);
    return find_way(ground, legs, from, to);
}
std::size_t count(const Way& way, StepKind kind) {
    return static_cast<std::size_t>(std::ranges::count_if(way.points, [&](const WayPoint& point) { return point.how == kind; }));
}

void on_the_level() {
    World world = meadow();
    const Way open = go(world, {-20.5, 0, 0.5}, {20.5, 0, 9.5});
    // One line, broken only because it is long. Its cost is that of the squares.
    CHECK(open.arrives && open.points.size() <= 4 && std::abs(open.costs - (32 + 9 * std::sqrt(2.0F))) < 0.01F);
    CHECK(walked(world, open) > 0);

    world.fill({0, 0, -32}, {0, 2, 20}, stone);  // a wall with one end
    const Way round = go(world, {-5.5, 0, 0.5}, {5.5, 0, 0.5});
    CHECK(round.arrives && round.costs > 40 && round.points.size() >= 3 && round.points.size() < 8 && walked(world, round) > 0);
    CHECK(std::ranges::any_of(round.points, [](const WayPoint& point) { return point.at.z > 21; }));

    world.at({0, 0, 3}) = world.at({0, 1, 3}) = air;  // a door
    const Way door = go(world, {-5.5, 0, 0.5}, {5.5, 0, 0.5});
    CHECK(door.arrives && door.costs < 15 && walked(world, door) > 0);
    world.at({0, 1, 3}) = stone;  // too low for them, but not for a child
    CHECK(go(world, {-5.5, 0, 0.5}, {5.5, 0, 0.5}).costs > 40);
    CHECK(go(world, {-5.5, 0, 0.5}, {5.5, 0, 0.5}, {.height = grains_of(0.9)}).costs < 15);
}

void up_and_down() {
    World world = meadow();
    for (int i = 0; i < 4; ++i) {  // stairs up to a terrace
        world.fill({5 + i, i, -3}, {5 + i, i, 3}, stairs);
        world.fill({6 + i, i, -3}, {20, i, 3}, stone);
    }
    const Way up = go(world, {0.5, 0, 0.5}, {15.5, 4, 0.5});
    CHECK(up.arrives && count(up, StepKind::jump) == 0 && std::abs(up.costs - 15) < 0.01F && walked(world, up) > 0);
    // Down over the edge would be four metres. Whoever does not fall at all goes back over the stairs; most jump off them half way.
    const Way down = go(world, {15.5, 4, 0.5}, {15.5, 0, 6.5}, {.farthest_fall = 0});
    CHECK(down.arrives && count(down, StepKind::fall) == 0 && walked(world, down) > 0);
    const Way brave = go(world, {15.5, 4, 0.5}, {15.5, 0, 6.5}, {.farthest_fall = grains_of(5)});
    CHECK(brave.arrives && count(brave, StepKind::fall) == 1 && std::abs(brave.costs - (6 + 4 * 0.5F)) < 0.01F && walked(world, brave) > 0);

    World blocks = meadow();
    blocks.fill({4, 0, -32}, {31, 0, 31}, stone);
    blocks.fill({8, 1, -32}, {31, 1, 31}, stone);
    const Way jumps = go(blocks, {0.5, 0, 0.5}, {12.5, 2, 0.5});
    CHECK(jumps.arrives && count(jumps, StepKind::jump) == 2 && std::abs(jumps.costs - 14) < 0.01F && walked(blocks, jumps) > 0);
    blocks.fill({8, 2, -32}, {31, 2, 31}, stone);  // two high: nobody gets up there, and it leads as near as one gets
    const Way none = go(blocks, {0.5, 0, 0.5}, {12.5, 3, 0.5});
    CHECK(!none.arrives && std::abs(none.points.back().at.x - 7.5) < 0.01 && walked(blocks, none) > 0);
}

void what_stands_about() {
    World world = meadow();
    world.fill({3, 0, -32}, {3, 0, 31}, fence);
    world.at({3, 0, 10}) = air;
    world.fill({6, 0, -32}, {6, 0, 31}, slab);
    world.fill({9, 0, -5}, {9, 1, 5}, grass);  // seen, but no obstacle
    const Way way = go(world, {0.5, 0, 0.5}, {12.5, 0, 0.5}, {.jump_costs = 30});
    CHECK(way.arrives && count(way, StepKind::jump) == 0 && walked(world, way) > 0);
    CHECK(count(go(world, {0.5, 0, 0.5}, {12.5, 0, 0.5}), StepKind::jump) == 1);  // over the fence, which is a metre high here

    World pond = meadow();
    pond.fill({-8, -2, -8}, {8, -2, 8}, stone);
    pond.fill({-8, -1, -8}, {8, -1, 8}, water);  // knee-deep
    const Way across = go(pond, {-12.5, 0, 0.5}, {12.5, 0, 0.5}, {.wade_costs = 0.1F}), dry = go(pond, {-12.5, 0, 0.5}, {12.5, 0, 0.5});
    CHECK(across.arrives && across.costs < 29 && dry.arrives && dry.costs > 29 && walked(pond, dry) > 0 && walked(pond, across) > 0);
    CHECK(std::ranges::all_of(dry.points, [](const WayPoint& point) { return point.at.y == 0; }));
    World lake({-1, -1, -1}, {2, 2, 2});
    lake.fill({-32, -6, -32}, {31, -6, 31}, stone);
    lake.fill({-32, -5, -32}, {-10, -1, 31}, stone), lake.fill({10, -5, -32}, {31, -1, 31}, stone);
    lake.fill({-9, -5, -32}, {9, -1, 31}, water);  // too deep to stand in
    CHECK(!go(lake, {-15.5, 0, 0.5}, {15.5, 0, 0.5}).arrives);
}

void nowhere() {
    World world = meadow();
    world.pack();
    Ground ground(world.map, world.table);
    CHECK(find_way(ground, {}, {0.5, 20, 0.5}, {3.5, 0, 0.5}).points.empty());  // begins in the air
    const Way out = find_way(ground, {}, {0.5, 0, 0.5}, {80.5, 0, 0.5});           // ends where nothing is loaded
    CHECK(!out.arrives && std::abs(out.points.back().at.x - 31.5) < 0.01);
    const Way here = find_way(ground, {}, {0.5, 0, 0.5}, {0.6, 0, 0.4});
    CHECK(here.arrives && here.points.size() == 1 && walked(world, here) == 1);
    WayFinder finder;
    CHECK(finder.begin(ground, {}, {-30.5, 0, -30.5}, {30.5, 0, 30.5}) && finder.go_on(ground, 10) == SearchEnd::searching && finder.looked_at() == 10);
    const Way part = finder.way(ground);
    CHECK(!part.arrives && part.points.size() > 1);
}

World rubble(Dice& dice) {
    World world = meadow();
    for (int i = 0; i < 500; ++i) {
        const int x = static_cast<int>(dice.next(40)) - 20, z = static_cast<int>(dice.next(40)) - 20, high = static_cast<int>(dice.next(4));
        constexpr std::array kKinds_{stone, stone, stone, slab, stairs, fence, grass};
        const CellId kind = kKinds_[dice.next(static_cast<std::uint32_t>(kKinds_.size()))];
        for (int y = 0; y < high; ++y) {
            world.at({x, y, z}) = stone;
        }
        world.at({x, high, z}) = kind;
    }
    return world;
}

// The same steps, but without any guess: slow and surely right.
float least(Ground& ground, const Legs& legs, const Standing& from, const Standing& to) {
    CellSteps steps(ground, legs);
    Search<Standing, StandingHash> search;
    search.begin(from, 0);
    const SearchEnd end = search.go_on(SIZE_MAX, [&](const Standing& at, auto&& step) {
        for (const CellSteps::Step& one : steps.from(at)) {
            step(one.to, one.costs, 0);
        }
    }, [](const Standing&) { return 0.0F; }, [&](const Standing& at) { return at == to; });
    std::vector<Search<Standing, StandingHash>::Leg> way;
    search.way(way);
    return end == SearchEnd::there ? way.back().costs : -1;
}

void by_chance() {
    Dice dice;
    int found = 0, arrived = 0, tried = 0;
    std::size_t looked_at = 0;
    for (int k = 0; k < 100; ++k) {
        World world = rubble(dice);
        world.pack();
        Ground ground(world.map, world.table);
        for (int i = 0; i < 8; ++i) {
            const auto along = [&] { return static_cast<double>(dice.next(40)) - 19.5; };
            const Place from{along(), 0, along()}, to{along(), 0, along()};
            CellSteps steps(ground, {});
            const std::optional<Standing> start = steps.standing(from), end = steps.standing(to);
            if (!start || !end) {
                continue;
            }
            ++tried;
            WayFinder finder;
            CHECK(finder.begin(ground, {}, from, to));
            finder.go_on(ground, SIZE_MAX);
            const Way way = finder.way(ground);
            const float best = least(ground, {}, *start, *end);
            CHECK(way.arrives == (best >= 0));
            if (way.arrives) {
                looked_at += finder.looked_at();
                ++found;
                CHECK(std::abs(way.costs - best) < 0.01F);
                CHECK(good_from(ground, {}, way) == way.points.size());
                arrived += walked(world, way, {.walk = std::array{4.3F, 1.4F, 7.0F}[static_cast<std::size_t>(i % 3)]}) > 0;
            }
        }
    }
    std::printf("of %d wishes %d had a way, and %d walkers got to the end of it; %zu places looked at for each\n", tried, found, arrived, looked_at / static_cast<std::size_t>(found));
    CHECK(found > 500 && arrived == found);
}

void land_that_changes() {
    World world = meadow();
    const Way way = go(world, {-10.5, 0, 0.5}, {10.5, 0, 0.5});
    {
        Ground ground(world.map, world.table);
        CHECK(good_from(ground, {}, way) == way.points.size());
    }
    world.fill({5, 0, -3}, {5, 2, 3}, stone);
    world.pack();
    Ground ground(world.map, world.table);
    CHECK(good_from(ground, {}, way) < way.points.size());
}

void many_at_once() {
    Dice dice;
    World world = rubble(dice);
    world.pack();
    std::vector<std::pair<Place, Place>> wanted;
    for (int i = 0; i < 100; ++i) {
        const auto along = [&] { return static_cast<double>(dice.next(40)) - 19.5; };
        const double a = along(), b = along(), c = along(), d = along();
        wanted.push_back({{a, 0, b}, {c, 0, d}});
    }
    std::vector<std::vector<Way>> all;
    std::vector<int> when;
    for (const unsigned threads : {1U, 4U}) {
        Jobs jobs(threads);
        WayRequests requests({.places_in_a_step = 400, .at_once = 8});
        std::vector<WayTicket> tickets;
        for (const auto& [from, to] : wanted) {
            tickets.push_back(requests.ask({}, from, to));
        }
        requests.cancel(tickets[7]);
        CHECK(requests.in_the_row() == 100 && requests.waits(tickets[0]) && !requests.waits(tickets[7]) && !requests.take(tickets[0]));
        std::vector<Way> ways(wanted.size());
        std::size_t got = 0;
        int steps = 0;
        for (; got < 99 && steps < 10000; ++steps) {
            requests.step(jobs, world.map, world.table);
            CHECK(requests.searching() <= 8);
            for (std::size_t i = 0; i < tickets.size(); ++i) {
                if (std::optional<Way> way = requests.take(tickets[i])) {
                    ways[i] = std::move(*way), ++got;
                    CHECK(!requests.take(tickets[i]));
                }
            }
        }
        CHECK(got == 99 && requests.searching() == 0 && requests.in_the_row() == 0);
        all.push_back(std::move(ways)), when.push_back(steps);
    }
    CHECK(when[0] == when[1]);
    Ground ground(world.map, world.table);
    for (std::size_t i = 0; i < wanted.size(); ++i) {
        const Way alone = i == 7 ? Way{} : find_way(ground, {}, wanted[i].first, wanted[i].second);
        for (const std::vector<Way>& ways : all) {
            CHECK(ways[i].points.size() == alone.points.size() && ways[i].arrives == alone.arrives && ways[i].costs == alone.costs);
        }
    }
    CHECK(throws<std::invalid_argument>([] { WayRequests({.places_in_a_step = 3, .at_once = 4}); }));
}

// A wall comes while the search is under way: what it found before must not lead through it.
void changed_while_searching() {
    World world = meadow();
    world.pack();
    Jobs jobs(2);
    WayRequests requests({.places_in_a_step = 5, .at_once = 1});
    const WayTicket ticket = requests.ask({}, {-10.5, 0, 0.5}, {10.5, 0, 0.5});
    requests.step(jobs, world.map, world.table), requests.step(jobs, world.map, world.table);
    world.fill({-6, 0, -20}, {-6, 2, 20}, stone);
    world.pack();
    std::optional<Way> way;
    for (int i = 0; i < 10000 && !way; ++i) {
        requests.step(jobs, world.map, world.table);
        way = requests.take(ticket);
    }
    CHECK(way && way->arrives && way->costs > 40 && walked(world, *way) > 0);
}

// Walks a journey to its end, or for so many seconds.
Journey::State travel(World& world, Walker& walker, Journey& journey, WayRequests& requests, Jobs& jobs, double seconds) {
    for (int i = 0; i < static_cast<int>(seconds * 60) && journey.state() != Journey::State::arrived && journey.state() != Journey::State::cannot; ++i) {
        requests.step(jobs, world.map, world.table);
        Ground ground(world.map, world.table);
        const Wishes wishes = journey.step(requests, ground, walker);
        turn(walker, wishes);
        step_walker(ground, walker, wishes, {}, {}, kStep);
    }
    return journey.state();
}

void journeys() {
    World world = meadow();
    world.pack();
    Jobs jobs(2);
    WayRequests requests;
    Walker walker;
    const auto from_the_west = [&] { walker = {}, walker.body.at = spot_of({-20.5, 0, 0.5}); };
    from_the_west();
    Journey journey({}, {20.5, 0, 0.5});
    CHECK(travel(world, walker, journey, requests, jobs, 3) == Journey::State::going && journey.times_asked() == 1);
    // A change far from the way does not matter; a wall across it does, and it walks round without ever touching that.
    world.fill({0, 0, 25}, {3, 2, 27}, stone), world.pack();
    CHECK(travel(world, walker, journey, requests, jobs, 0.5) == Journey::State::going && journey.times_asked() == 1);
    world.fill({10, 0, -10}, {10, 2, 10}, stone), world.pack();
    CHECK(travel(world, walker, journey, requests, jobs, 60) == Journey::State::arrived && journey.times_asked() == 2);
    CHECK(std::abs(place_of(walker.body.at).x - 20.5) < 0.3 && std::abs(place_of(walker.body.at).z - 0.5) < 0.3);

    from_the_west();
    world.fill({12, 0, -32}, {12, 2, 31}, stone), world.pack();  // nobody gets there now
    Journey shut({}, {20.5, 0, 0.5});
    CHECK(travel(world, walker, shut, requests, jobs, 60) == Journey::State::cannot && std::abs(place_of(walker.body.at).x - 11.5) < 0.3);

    // One that may look at few places gets there all the same, in several parts.
    from_the_west();
    world.fill({12, 0, 20}, {12, 2, 20}, air), world.pack();
    WayRequests hasty({.places_for_one = 300});
    Journey parts({}, {-10.5, 0, 25.5});
    CHECK(travel(world, walker, parts, hasty, jobs, 60) == Journey::State::arrived);
    Journey given_up({}, {20.5, 0, 0.5});
    from_the_west();
    travel(world, walker, given_up, requests, jobs, 0.02);
    given_up.end(requests);
    CHECK(requests.in_the_row() == 0 || requests.searching() <= 1);
}

}  // namespace

int main() {
    on_the_level();
    up_and_down();
    what_stands_about();
    nowhere();
    by_chance();
    land_that_changes();
    many_at_once();
    changed_while_searching();
    journeys();
}

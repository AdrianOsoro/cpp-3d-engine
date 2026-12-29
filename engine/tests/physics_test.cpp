// Sweeps against a slow version that moves by sixteenths, rays against a search through all boxes, and bodies thrown about.
#include "engine/physics/bodies.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "engine/physics/ray.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tests/small_world.hpp"

using namespace small_world;

namespace {

constexpr float kStep = 1.0F / 60;

World mixed(Dice& dice, std::uint32_t one_in) {
    World world;
    for (Cells& section : world.cells) {
        for (CellId& cell : section) {
            cell = dice.next(one_in) == 0 ? static_cast<CellId>(1 + dice.next(kKinds - 1)) : CellId{air};
        }
    }
    world.pack();
    return world;
}

// Every solid sixteenth of a cell on its own; places in sixteenths.
bool fine_solid(World& world, const std::array<int, 3>& p) {
    static const std::vector<Look> all = looks();
    static const std::vector<Feel> feel = feels();
    const Int3 cell{floor_div(p[0], 16), floor_div(p[1], 16), floor_div(p[2], 16)};
    if (!world.box.contains(floor_div(cell, kSectionEdge))) {
        return cell.y < world.box.low.y * kSectionEdge || !world.box.contains(floor_div(Int3{cell.x, 0, cell.z}, kSectionEdge));
    }
    const CellId id = world.at(cell);
    if (id == air || feel[id] != Feel::solid) {
        return false;
    }
    const std::array<int, 3> in{p[0] - cell.x * 16, p[1] - cell.y * 16, p[2] - cell.z * 16};
    return all[id].boxes.empty() || std::ranges::any_of(all[id].boxes, [&](const Box& box) {
        return in[0] >= box.low[0] && in[0] < box.high[0] && in[1] >= box.low[1] && in[1] < box.high[1] && in[2] >= box.low[2] && in[2] < box.high[2];
    });
}

bool fine_free(World& world, const std::array<int, 3>& low, const std::array<int, 3>& size) {
    for (int x = low[0]; x < low[0] + size[0]; ++x) {
        for (int y = low[1]; y < low[1] + size[1]; ++y) {
            for (int z = low[2]; z < low[2] + size[2]; ++z) {
                if (fine_solid(world, {x, y, z})) {
                    return false;
                }
            }
        }
    }
    return true;
}

void sweeps_like_the_slow_version() {
    Dice dice;
    constexpr Grains kSixteenth = kGrains / 16;
    int moved = 0, stopped = 0;
    for (const std::uint32_t one_in : {4U, 12U, 60U}) {
        World world = mixed(dice, one_in);
        Ground ground(world.map, world.table);
        for (int i = 0; i < 4000; ++i) {
            // Some start near the edge of the loaded land, so that they meet it.
            const auto place = [&] { return static_cast<int>(dice.next(66 * 16)) - 33 * 16; };
            const std::array<int, 3> low{place(), place(), place()};
            const std::array<int, 3> size{1 + static_cast<int>(dice.next(20)), 1 + static_cast<int>(dice.next(30)), 1 + static_cast<int>(dice.next(20))};
            Span3 box;
            for (std::size_t axis = 0; axis < 3; ++axis) {
                box.low[axis] = low[axis] * kSixteenth;
                box.high[axis] = (low[axis] + size[axis]) * kSixteenth;
            }
            const bool free = fine_free(world, low, size);
            CHECK(is_free(ground, box) == free);
            if (!free) {
                continue;
            }
            const int axis = static_cast<int>(dice.next(3)), distance = static_cast<int>(dice.next(97)) - 48;
            int gone = 0;
            for (std::array<int, 3> at = low; gone != distance;) {
                at[static_cast<std::size_t>(axis)] += distance > 0 ? 1 : -1;
                if (!fine_free(world, at, size)) {
                    break;
                }
                gone += distance > 0 ? 1 : -1;
            }
            CHECK(sweep(ground, box, axis, distance * kSixteenth) == gone * kSixteenth);
            ++(gone == distance ? moved : stopped);
        }
    }
    CHECK(moved > 500 && stopped > 500);
}

void rays_like_the_slow_version() {
    Dice dice;
    const std::vector<Look> all = looks();
    const std::vector<Box> cube(1);
    int hits = 0;
    for (int round = 0; round < 6; ++round) {
        World world({0, 0, 0}, {1, 1, 1});
        for (int i = 0; i < 3000; ++i) {
            world.at({static_cast<int>(dice.next(32)), static_cast<int>(dice.next(32)), static_cast<int>(dice.next(32))}) = static_cast<CellId>(1 + dice.next(kKinds - 1));
        }
        world.pack();
        Ground ground(world.map, world.table);
        for (int i = 0; i < 500; ++i) {
            const auto part = [&](double from, double to) { return from + (to - from) * dice.next(100000) / 100000.0; };
            const std::array<double, 3> from{part(1, 31), part(1, 31), part(1, 31)};
            // Every fifth looks straight along an axis.
            const Vec3 way = i % 5 == 0 ? Vec3{i % 10 == 0 ? -1.0F : 1.0F, 0, 0} : unit({static_cast<float>(part(-1, 1)), static_cast<float>(part(-1, 1)), static_cast<float>(part(-1, 1.01))});
            const double length = std::hypot(double{way.x}, double{way.y}, double{way.z});
            const std::array<double, 3> along{way.x / length, way.y / length, way.z / length};
            const bool liquids = i % 2 == 0;
            constexpr double kReach = 14;
            double nearest = std::numeric_limits<double>::infinity();
            for (int c = 0; c < 32 * 32 * 32; ++c) {
                const std::array<int, 3> cell{c & 31, c >> 10, c >> 5 & 31};
                const CellId id = world.cells[0][static_cast<std::size_t>(c)];
                if (id == air || (id == water && !liquids)) {
                    continue;
                }
                for (const Box& box : all[id].boxes.empty() ? cube : all[id].boxes) {
                    double in = 0, out = kReach;
                    for (std::size_t axis = 0; axis < 3; ++axis) {
                        const double low = cell[axis] + box.low[axis] / 16.0 - from[axis], high = cell[axis] + box.high[axis] / 16.0 - from[axis];
                        if (along[axis] == 0) {
                            out = low <= 0 && high > 0 ? out : -1;
                        } else {
                            in = std::max(in, std::min(low / along[axis], high / along[axis]));
                            out = std::min(out, std::max(low / along[axis], high / along[axis]));
                        }
                    }
                    if (in < out) {
                        nearest = std::min(nearest, in);
                    }
                }
            }
            const auto seen = look_along(ground, {from[0], from[1], from[2]}, way, kReach, liquids);
            if (seen && seen->id == kUnknown) {
                CHECK(nearest > seen->distance);  // it left the loaded land first
                continue;
            }
            CHECK(seen.has_value() == (nearest <= kReach));
            if (seen) {
                ++hits;
                CHECK(std::abs(seen->distance - nearest) < 1e-9 && seen->id == world.at(seen->cell));
            }
        }
    }
    CHECK(hits > 1000);
}

void rays_name_the_side() {
    World world;
    world.at({3, 2, 3}) = stone;
    world.at({3, 2, 8}) = slab;
    world.at({-3, 2, 3}) = grass;
    world.pack();
    Ground ground(world.map, world.table);
    const auto seen = [&](Place from, Vec3 way) { return look_along(ground, from, way, 20).value(); };
    CHECK(seen({0.5, 2.5, 3.5}, {1, 0, 0}).side == Side::west && seen({0.5, 2.5, 3.5}, {2, 0, 0}).distance == 2.5);
    CHECK(seen({6.5, 2.5, 3.5}, {-1, 0, 0}).side == Side::east);
    CHECK(seen({3.5, 9, 3.5}, {0, -1, 0}).side == Side::up && seen({3.5, -5, 3.5}, {0, 1, 0}).side == Side::down);
    CHECK(seen({3.5, 2.5, 0}, {0, 0, 1}).side == Side::north && seen({3.5, 2.5, 6}, {0, 0, -1}).side == Side::south);
    CHECK(seen({3.5, 5, 8.5}, {0, -1, 0}).distance == 2.5);  // the slab is half as high
    CHECK(seen({0, 2.5, 3.5}, {-1, 0, 0}).id == grass);
    CHECK(seen({3.5, 2.5, 3.5}, {1, 0, 0}).distance == 0);  // an eye inside the stone
    CHECK(seen({20.5, 2.5, 20.5}, {1, 0, 0}).id == kUnknown);
    CHECK(!look_along(ground, {0.5, 2.5, 3.5}, {1, 0, 0}, 2.4));
}

void nothing_gets_through_a_wall() {
    // Walls one sixteenth to one cell thick, and bodies at 100 metres a second, in steps as long as a tenth of a second.
    World world;
    world.fill({-32, -1, -32}, {31, -1, 31}, stone);
    world.fill({10, 0, -32}, {10, 20, 31}, stone);
    world.fill({-10, 0, -32}, {-10, 20, 31}, stone);
    world.fill({-9, 21, -32}, {9, 21, 31}, slab);
    world.pack();
    Ground ground(world.map, world.table);
    Dice dice;
    Nature nature;
    nature.fastest_fall = 100;
    for (int i = 0; i < 3000; ++i) {
        Body body;
        body.step = i % 2 == 0 ? grains_of(0.5) : 0;
        body.steered = true;
        body.at = spot_of({dice.next(180) / 10.0 - 8.5, dice.next(180) / 10.0, dice.next(400) / 10.0 - 20});
        const auto speed = [&] { return static_cast<float>(dice.next(201)) - 100; };
        for (int step = 0; step < 12; ++step) {
            if (step % 4 == 0) {
                body.velocity = {speed(), speed(), speed() / 20};
            }
            step_body(ground, body, {}, nature, i % 3 == 0 ? 0.1F : kStep);
            CHECK(is_free(ground, body.box()));
            const Place at = place_of(body.at);
            CHECK(at.x >= -8.71 && at.x <= 9.71 && at.y >= 0 && at.y + 1.79 <= 21);
        }
    }
    // Speeds that are no numbers do no harm.
    Body body;
    body.at = spot_of({0.5, 3, 0.5});
    body.velocity = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()};
    step_body(ground, body, {}, nature, kStep);
    CHECK(is_free(ground, body.box()) && place_of(body.at).y < 6 && std::isfinite(body.velocity.x));
}

void lies_still_on_the_ground() {
    World world;
    world.fill({-32, -1, -32}, {31, -1, 31}, stone);
    world.at({4, 0, 4}) = slab;
    world.at({8, 0, 8}) = fence;
    world.pack();
    Ground ground(world.map, world.table);
    const auto rests_at = [&](Place from) {
        Body body;
        body.at = spot_of(from);
        body.velocity = {0, -3, 0};
        for (int i = 0; i < 200; ++i) {
            step_body(ground, body, look_round(ground, body), {}, kStep);
        }
        CHECK(body.on_ground && body.velocity.y == 0);
        return place_of(body.at).y;
    };
    CHECK(rests_at({0.5, 9, 0.5}) == 0 && rests_at({4.5, 9, 4.5}) == 0.5 && rests_at({8.5, 9, 8.5}) == 1);
    CHECK(rests_at({0.5, 0, 0.5}) == 0);

    // True to the laws of falling: 20 m/s2 for half a second are 2.5 metres.
    Body falling;
    falling.at = spot_of({0.5, 20, 0.5});
    for (int i = 0; i < 30; ++i) {
        step_body(ground, falling, {}, {}, kStep);
    }
    CHECK(std::abs(place_of(falling.at).y - 17.5) < 0.1 && std::abs(falling.velocity.y + 10) < 0.01F);

    // Something that slides comes to rest.
    Body sliding;
    sliding.at = spot_of({0.5, 0, 0.5});
    sliding.velocity = {8, 0, 0};
    for (int i = 0; i < 120; ++i) {
        step_body(ground, sliding, {}, {}, kStep);
    }
    CHECK(place_of(sliding.at).x > 1 && std::abs(sliding.velocity.x) < 0.01F);
}

void water_carries() {
    World world;
    world.fill({-32, -20, -32}, {31, -20, 31}, stone);
    world.fill({-32, -19, -32}, {31, -1, 31}, water);
    world.pack();
    Ground ground(world.map, world.table);
    Body body;
    body.at = spot_of({0.5, 20, 0.5});
    float deepest = 0;
    for (int i = 0; i < 1200; ++i) {
        step_body(ground, body, look_round(ground, body), {}, kStep);
        deepest = std::min(deepest, static_cast<float>(place_of(body.at).y));
    }
    // It dives in, comes up again, and floats with its head out: 0.85 of 1.8 metres under the surface at -0.125.
    CHECK(deepest < -2.5F && deepest > -19);
    CHECK(std::abs(place_of(body.at).y - (-0.125 - 0.85 * 1.8)) < 0.02 && !body.on_ground);
}

void let_out_of_walls() {
    World world;
    world.fill({-32, -32, -32}, {31, -1, 31}, stone);
    world.fill({5, 0, 5}, {5, 3, 5}, stone);
    world.pack();
    Ground ground(world.map, world.table);
    const auto let_out = [&](Place from, int steps) {
        Body body;
        body.at = spot_of(from);
        for (int i = 0; i < steps; ++i) {
            const Spot before = body.at;
            step_body(ground, body, {}, {}, kStep);
            for (std::size_t axis = 0; axis < 3; ++axis) {
                CHECK(std::abs(body.at[axis] - before[axis]) <= grains_of(0.4));  // gently; the rest is falling
            }
        }
        CHECK(is_free(ground, body.box()) && !body.in_a_wall);
        return place_of(body.at);
    };
    const Place beside = let_out({5.2, 0, 5.5}, 60);
    CHECK(std::abs(beside.x - 4.7) < 1e-4 && beside.y == 0);  // the nearest side is the west
    CHECK(let_out({0.5, -1, 0.5}, 60).y == 0);
    CHECK(let_out({0.5, -20, 0.5}, 600).y == 0);  // deep in the rock: up to the ground

    // Where nothing is loaded, one waits, and goes on when the land has come.
    Body body;
    body.at = spot_of({40, 5, 0});
    body.velocity = {3, -9, 0};
    const Spot before = body.at;
    for (int i = 0; i < 100; ++i) {
        step_body(ground, body, look_round(ground, body), {}, kStep);
    }
    CHECK(body.at == before && body.in_a_wall);
    World east({1, -1, -1}, {1, 2, 2});
    east.fill({32, -32, -32}, {63, -1, 31}, stone);
    east.pack();
    world.map.add(east.box, east.packed);
    Ground more(world.map, world.table);
    for (int i = 0; i < 100; ++i) {
        step_body(more, body, look_round(more, body), {}, kStep);
    }
    CHECK(place_of(body.at).y == 0 && body.on_ground);
}

void any_body_in_any_cell() {
    // Whoever is free stays free, whoever is not gets out or stays where he is held: never deeper, and never out of the land.
    Dice dice;
    for (const std::uint32_t one_in : {2U, 3U, 6U, 25U}) {
        World world = mixed(dice, one_in);
        Ground ground(world.map, world.table);
        int free_at_last = 0;
        for (int i = 0; i < 1500; ++i) {
            Body body;
            body.half_width = grains_of(0.1 + dice.next(10) / 10.0);
            body.height = grains_of(0.1 + dice.next(30) / 10.0);
            body.step = i % 2 == 0 ? grains_of(0.5) : 0;
            body.keeps_to_edges = i % 5 == 0;
            body.at = {static_cast<Grains>(dice.next(60U << kGrainBits)) - 30 * kGrains, static_cast<Grains>(dice.next(60U << kGrainBits)) - 30 * kGrains,
                       static_cast<Grains>(dice.next(60U << kGrainBits)) - 30 * kGrains};
            bool free = is_free(ground, body.box());
            for (int step = 0; step < 90; ++step) {
                if (step % 20 == 0) {
                    const auto speed = [&] { return static_cast<float>(dice.next(201)) - 100; };
                    body.velocity = {speed(), speed(), speed()};
                }
                step_body(ground, body, look_round(ground, body), {}, kStep);
                const bool now = is_free(ground, body.box());
                CHECK(now || !free);
                free = now;
            }
            free_at_last += free ? 1 : 0;
        }
        CHECK(free_at_last > (one_in < 6 ? 300 : 1300));
    }
}

void any_number_of_threads() {
    Dice dice;
    World world = mixed(dice, 30);
    std::vector<Body> bodies(2000);
    for (Body& body : bodies) {
        body.at = spot_of({dice.next(600) / 10.0 - 30, dice.next(600) / 10.0 - 30, dice.next(600) / 10.0 - 30});
        body.velocity = {static_cast<float>(dice.next(40)) - 20, 0, static_cast<float>(dice.next(40)) - 20};
    }
    std::vector<std::vector<Body>> ends;
    for (const unsigned threads : {1U, 3U, 16U}) {
        Jobs jobs(threads);
        std::vector<Body>& crowd = ends.emplace_back(bodies);
        for (int step = 0; step < 60; ++step) {
            step_bodies(jobs, world.map, world.table, crowd, {}, kStep);
        }
    }
    for (const std::vector<Body>& end : ends) {
        for (std::size_t i = 0; i < end.size(); ++i) {
            CHECK(end[i].at == ends[0][i].at && end[i].velocity.x == ends[0][i].velocity.x && end[i].velocity.y == ends[0][i].velocity.y);
        }
    }
}

void far_from_the_middle() {
    // 300 km out a body behaves to the grain as it does near the middle.
    const int far = 320000 / kSectionEdge;
    World near({0, 0, 0}, {1, 1, 1}), away({far, 0, -far}, {1, 1, 1});
    for (World* world : {&near, &away}) {
        const Int3 corner = world->box.low * kSectionEdge;
        world->fill(corner, corner + Int3{31, 0, 31}, stone);
        world->fill(corner + Int3{12, 1, 0}, corner + Int3{12, 1, 31}, stairs);
        world->pack();
    }
    Body a;
    a.at = spot_of({8.3, 3, 8.7});
    a.step = grains_of(0.5);
    a.steered = true;
    Body b = a;
    const Spot corner{Grains{far} * 32 * kGrains, 0, -Grains{far} * 32 * kGrains};
    b.at = {a.at[0] + corner[0], a.at[1], a.at[2] + corner[2]};
    Ground ga(near.map, near.table), gb(away.map, away.table);
    for (int i = 0; i < 100; ++i) {
        a.velocity.x = b.velocity.x = 4;
        step_body(ga, a, {}, {}, kStep);
        step_body(gb, b, {}, {}, kStep);
        CHECK(b.at[0] - corner[0] == a.at[0] && b.at[1] == a.at[1] && b.at[2] - corner[2] == a.at[2]);
    }
    CHECK(place_of(a.at).x > 13);
}

// Beside a wall, on the ground, one step from a corner: exactly the boxes whose sides meet, not those that only meet at an edge.
void knows_what_it_touches() {
    World world;
    world.fill({-8, -1, -8}, {8, -1, 8}, stone);
    world.fill({1, 0, -8}, {1, 3, 8}, stone);
    world.at({-3, 0, 0}) = slab;
    world.pack();
    Ground ground(world.map, world.table);
    std::vector<Span3> touched;
    const auto box = [](Grains x0, Grains y0, Grains z0, Grains x1, Grains y1, Grains z1) { return Span3{{x0, y0, z0}, {x1, y1, z1}}; };
    const Grains m = kGrains;
    touched_by(ground, box(m / 4, 0, m / 4, m, m, m / 2), touched);
    CHECK(touched.size() == 2);  // the ground, and the wall to the east
    CHECK(std::ranges::count_if(touched, [&](const Span3& one) { return one.high[1] == 0 && one.low[0] == 0; }) == 1);
    CHECK(std::ranges::count_if(touched, [&](const Span3& one) { return one.low[0] == m && one.low[1] == 0; }) == 1);
    touched_by(ground, box(m / 4, 1, m / 4, m - 1, m, m / 2), touched);  // a grain away from both
    CHECK(touched.empty());
    touched_by(ground, box(-3 * m, m / 2, 0, -2 * m, m, m), touched);  // on the slab: its real top, not the cell's
    CHECK(touched.size() == 1 && touched[0].high[1] == m / 2);
}

}  // namespace

int main() {
    CHECK(throws<std::invalid_argument>([] { SolidTable(looks(), {}); }));
    sweeps_like_the_slow_version();
    rays_like_the_slow_version();
    rays_name_the_side();
    nothing_gets_through_a_wall();
    lies_still_on_the_ground();
    water_carries();
    let_out_of_walls();
    any_body_in_any_cell();
    any_number_of_threads();
    far_from_the_middle();
    knows_what_it_touches();
}

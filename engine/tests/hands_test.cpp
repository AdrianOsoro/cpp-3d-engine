// Hands in a small world: taking, putting down, picking, doors, and what may not be done.
#include "engine/hands/hands.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <tuple>

#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tests/plain_changer.hpp"
#include "engine/tests/small_world.hpp"

using namespace engine;

namespace {

constexpr float kStep = 1.0F / 60;

enum Kind : CellId { air, stone, slab_low, slab_high, stair_n, stair_e, stair_s, stair_w, low_shut, up_shut, low_open, up_open, flower, ladder_s, water, rock_bottom, herbs, plank, slab_both, right_low, right_up, kNames };

SolidTable solids() {
    std::vector<Look> looks(kNames);
    std::vector<Feel> feels(kNames, Feel::solid);
    looks[air].empty = true;
    looks[slab_low].boxes = {{{0, 0, 0}, {16, 8, 16}}};
    looks[slab_high].boxes = {{{0, 8, 0}, {16, 16, 16}}};
    looks[stair_n].boxes = {{{0, 0, 0}, {16, 8, 16}}, {{0, 8, 0}, {16, 16, 8}}};
    looks[stair_e].boxes = {{{0, 0, 0}, {16, 8, 16}}, {{8, 8, 0}, {16, 16, 16}}};
    looks[stair_s].boxes = {{{0, 0, 0}, {16, 8, 16}}, {{0, 8, 8}, {16, 16, 16}}};
    looks[stair_w].boxes = {{{0, 0, 0}, {16, 8, 16}}, {{0, 8, 0}, {8, 16, 16}}};
    looks[low_shut].boxes = looks[up_shut].boxes = {{{0, 0, 0}, {16, 16, 3}}};  // on the north side of its cell
    looks[low_open].boxes = looks[up_open].boxes = {{{0, 0, 0}, {3, 16, 16}}};
    looks[right_low].boxes = looks[right_up].boxes = looks[low_shut].boxes;
    looks[flower].boxes = {{{6, 0, 6}, {10, 10, 10}}};
    looks[ladder_s].boxes = {{{0, 0, 0}, {16, 16, 2}}};
    looks[water].boxes = {{{0, 0, 0}, {16, 14, 16}}};
    looks[herbs].boxes = {{{2, 0, 2}, {14, 12, 14}}};
    feels[air] = feels[flower] = feels[herbs] = Feel::passable;
    feels[ladder_s] = Feel::climbable;
    feels[water] = Feel::liquid;
    return SolidTable(looks, feels);
}

HandTable rules() {
    HandTable table = plain_hands(kNames);
    const auto form = [&](auto chosen) {
        std::array<CellId, kPlacings> all{};
        for (const Side side : kSides) {
            for (std::size_t quarter = 0; quarter < 4; ++quarter) {
                for (const bool upper : {false, true}) {
                    const Placing placing{side, quarter, upper};
                    all[index_of(placing)] = chosen(placing);
                }
            }
        }
        table.forms.push_back(all);
        return static_cast<std::uint32_t>(table.forms.size() - 1);
    };
    table.kinds[slab_low].forms = form([](Placing p) { return p.upper ? CellId{slab_high} : CellId{slab_low}; });
    table.kinds[slab_high].held = table.kinds[slab_both].held = slab_low;
    table.kinds[slab_low].doubled = table.kinds[slab_high].doubled = slab_both;
    table.kinds[slab_high].open_side = Side::down;
    table.kinds[stair_n].forms = form([](Placing p) { return static_cast<CellId>(stair_n + p.quarter); });
    for (const CellId id : {stair_e, stair_s, stair_w}) {
        table.kinds[id].held = stair_n;
    }
    for (const auto& [low, up, low_used, up_used] : {std::tuple{low_shut, up_shut, low_open, up_open}, {low_open, up_open, low_shut, up_shut}}) {
        table.kinds[low] = {.held = low_shut, .used = low_used, .other = {0, 1, 0}, .other_id = up, .rests = true};
        table.kinds[up] = {.held = low_shut, .used = up_used, .other = {0, -1, 0}, .other_id = low};
    }
    // Doors that look north; the open forms of the right one are left out.
    table.kinds[right_low] = {.held = low_shut, .other = {0, 1, 0}, .other_id = right_up, .rests = true, .rehung = low_shut, .hangs_right = true};
    table.kinds[right_up] = {.held = low_shut, .other = {0, -1, 0}, .other_id = right_low, .rehung = up_shut, .hangs_right = true};
    table.kinds[low_shut].rehung = right_low;
    table.kinds[up_shut].rehung = right_up;
    table.kinds[flower].rests = true;
    table.kinds[ladder_s].rests = true;
    table.kinds[ladder_s].rests_on = Side::north;
    table.kinds[ladder_s].forms = form([](Placing p) { return p.side == Side::south ? CellId{ladder_s} : kUnknown; });
    table.kinds[water] = {.stays = true, .gives_way = true};
    table.kinds[rock_bottom].stays = true;
    table.kinds[herbs].gives_way = true;
    table.check();
    return table;
}

struct Test {
    Test() : world({-1, -1, -1}, {2, 2, 2}, solids()), table(rules()), changer(world.map) {
        world.fill({-32, -1, -32}, {31, -1, 31}, stone);
        world.pack();
        stand({0.5, 0, 0.5});
    }
    CellId at(Int3 place) { return CellReader(world.map).at(place); }
    void set(Int3 place, CellId id) { CHECK(changer.change({{.cell = place, .after = id}})); }
    void look_at(Place to) {
        const Vec3 way = to - walker.eye().at;
        walker.yaw = std::atan2(way.x, -way.z);
        walker.pitch = std::atan2(way.y, std::hypot(way.x, way.z));
    }
    void stand(Place feet) {
        walker.body.at = spot_of(feet);
        walker.body.velocity = {};
    }
    std::size_t step(const Wishes& wishes) {
        Ground ground(world.map, world.table);
        step_hands(ground, table, hands, walker, others, wishes, {}, kStep, deed);
        CHECK(changer.change(deed));
        return deed.size();
    }
    int deeds_in(int steps, const Wishes& wishes) {
        int deeds = 0;
        for (int i = 0; i < steps; ++i) {
            deeds += step(wishes) > 0 ? 1 : 0;
        }
        return deeds;
    }
    // How many cells one press of the button changes.
    std::size_t click() {
        const std::size_t changed = step({.use = true});
        step({});
        return changed;
    }

    small_world::World world;
    HandTable table;
    small_world::PlainChanger changer;
    Hands hands;
    Walker walker;
    std::vector<Body> others;
    Deed deed;
};

void looks_no_further_than_five_metres() {
    Test t;
    t.set({0, 1, -5}, stone);  // its near side is at z = -4, four and a half metres away
    t.look_at({0.5, 1.6, -4.5});
    t.step({});
    CHECK(t.hands.seen && t.hands.seen->cell == (Int3{0, 1, -5}) && t.hands.seen->side == Side::south);
    t.stand({0.5, 0, 1.5});
    t.step({});
    CHECK(!t.hands.seen);
    CHECK(t.deeds_in(60, {.strike = true}) == 0 && t.at({0, 1, -5}) == stone);
    // The end of what is loaded can be neither taken nor built on.
    t.hands.row[0] = plank;
    t.stand({30.5, 0, 0.5});
    t.look_at({40, 1.6, 0.5});
    CHECK(t.step({.strike = true, .use = true, .pick = true}) == 0 && !t.hands.seen);
}

void takes_away() {
    Test t;
    for (int z = -2; z >= -4; --z) {
        t.set({0, 1, z}, plank);
    }
    t.look_at({0.5, 1.62, -5});
    // A quarter of a second for each: 15 steps.
    CHECK(t.deeds_in(14, {.strike = true}) == 0 && t.hands.struck > 0.9F);
    CHECK(t.step({.strike = true}) == 1 && t.deed[0] == (Change{.cell = {0, 1, -2}, .after = air, .before = plank}));
    CHECK(t.at({0, 1, -2}) == air && t.at({0, 1, -3}) == plank);
    CHECK(t.deeds_in(15, {.strike = true}) == 1 && t.at({0, 1, -3}) == air);
    // Letting go, or looking at another cell, begins anew.
    t.deeds_in(10, {.strike = true});
    t.step({});
    CHECK(t.hands.struck == 0 && t.deeds_in(14, {.strike = true}) == 0);
    t.look_at({0.5, 0, -1.5});
    CHECK(t.deeds_in(14, {.strike = true}) == 0 && t.deeds_in(1, {.strike = true}) == 1);
    CHECK(t.at({0, 1, -4}) == plank && t.at({0, -1, -2}) == air);

    t.set({0, 0, -3}, rock_bottom);
    t.look_at({0.5, 0.5, -2});
    CHECK(t.deeds_in(100, {.strike = true}) == 0 && t.hands.struck == 0);
}

void puts_down() {
    Test t;
    t.hands.row[0] = plank;
    t.look_at({0.5, 0, -2.5});
    CHECK(t.click() == 1 && t.at({0, 0, -3}) == plank);
    // The button held: one at once, then four in a second, each in front of the last.
    t.set({0, 0, -3}, air);
    t.set({0, 1, -5}, stone);
    t.look_at({0.5, 1.6, -4});
    CHECK(t.deeds_in(31, {.use = true}) == 3);
    CHECK(t.at({0, 1, -4}) == plank && t.at({0, 1, -3}) == plank && t.at({0, 1, -2}) == plank && t.at({0, 1, -1}) == air);

    // Never into oneself, nor into anybody else.
    t.look_at({0.5, 0, 0.4});
    CHECK(t.click() == 0);
    t.look_at({2.5, 0, 0.5});
    t.others.emplace_back().at = spot_of({3.2, 0, 0.5});  // 0.3 to each side
    CHECK(t.click() == 0);
    t.others[0].at = spot_of({3.31, 0, 0.5});
    CHECK(t.click() == 1 && t.at({2, 0, 0}) == plank);
    // Feet are no obstacle to what is no obstacle to them.
    t.stand({10.5, 0, 0.5});
    t.hands.row[0] = flower;
    t.look_at({10.5, 0, 0.4});
    CHECK(t.click() == 1 && t.at({10, 0, 0}) == flower);

    // An empty hand puts nothing down. Herbs give way.
    t.stand({0.5, 0, 10.5});
    t.set({0, 0, 13}, herbs);
    t.look_at({0.5, 0.3, 13.2});
    t.hands.row[0] = kUnknown;
    CHECK(t.click() == 0);
    t.hands.row[0] = plank;
    CHECK(t.click() == 1 && t.at({0, 0, 13}) == plank);
    // One looks through water at what is under it, and fills the water.
    t.set({5, -1, 13}, water);
    t.set({5, -2, 13}, stone);
    t.stand({5.5, 0, 12.8});
    t.look_at({5.5, -1, 13.6});
    CHECK(t.click() == 1 && t.at({5, -1, 13}) == plank);
}

void chooses_forms() {
    Test t;
    t.hands.row[0] = stair_n;
    const std::array<std::pair<Place, CellId>, 4> ways{{{{0.5, 0, -2.5}, stair_n}, {{3.5, 0, 0.5}, stair_e}, {{0.5, 0, 3.5}, stair_s}, {{-2.5, 0, 0.5}, stair_w}}};
    for (const auto& [to, wanted] : ways) {
        t.look_at(to);
        CHECK(t.click() == 1 && t.at({static_cast<int>(std::floor(to.x)), 0, static_cast<int>(std::floor(to.z))}) == wanted);
    }
    t.stand({10.5, 0, 0.5});
    t.set({10, 1, -3}, stone);
    t.hands.row[0] = slab_low;
    for (const auto& [height, wanted] : {std::pair{1.8, slab_high}, {1.2, slab_low}}) {
        t.look_at({10.5, height, -2});
        CHECK(t.click() == 1 && t.at({10, 1, -2}) == wanted);
        t.set({10, 1, -2}, air);
    }
    // A ladder goes on a wall and nowhere else.
    t.hands.row[0] = ladder_s;
    CHECK(t.click() == 1 && t.at({10, 1, -2}) == ladder_s);
    t.look_at({12.5, 0, -1.5});
    CHECK(t.click() == 0);
}

void picks() {
    Test t;
    t.set({0, 1, -3}, stair_w);
    t.look_at({0.2, 1.7, -2.5});
    t.hands.row[3] = plank;
    t.step({.pick = true, .slot = 2});
    CHECK(t.hands.slot == 2 && t.hands.row[2] == stair_n);
    t.set({0, 1, -3}, plank);
    t.step({.pick = true});
    CHECK(t.hands.slot == 2);  // still the same press
    t.step({});
    t.step({.pick = true});
    CHECK(t.hands.slot == 3 && t.hands.row[2] == stair_n);  // it was in the row already
    for (const auto& [scroll, wanted] : {std::pair{1, 4U}, {-5, 8U}, {2, 1U}, {20, 3U}, {-31, 8U}}) {
        t.step({.scroll = scroll});
        CHECK(t.hands.slot == wanted);
    }
    t.step({.slot = 77});
    CHECK(t.hands.slot == 8);
}

void doors() {
    Test t;
    t.hands.row = {low_shut, plank};
    t.look_at({0.5, 0, -2.5});
    CHECK(t.click() == 2 && t.at({0, 0, -3}) == low_shut && t.at({0, 1, -3}) == up_shut);
    // A click asks for the half that was clicked, once for each press. The rules of the cells bring the other half along.
    t.look_at({0.5, 1.5, -2.9});
    CHECK(t.deeds_in(120, {.use = true}) == 1 && t.at({0, 1, -3}) == up_open && t.at({0, 0, -3}) == low_shut);
    t.step({});
    t.look_at({0.5, 0.5, -2.9});
    CHECK(t.click() == 1 && t.at({0, 0, -3}) == low_open);
    t.set({0, 0, -3}, low_shut);
    // Whoever crouches builds in front of the door instead.
    t.walker.crouching = true;
    t.look_at({0.5, 0.5, -2.81});
    t.step({.slot = 1});
    CHECK(t.click() == 1 && t.at({0, 0, -3}) == low_shut && t.at({0, 0, -2}) == plank);
    t.walker.crouching = false;

    // No room above, or nothing to stand on: no door.
    t.stand({10.5, 0, 0.5});
    t.hands.slot = 0;
    t.set({10, 1, -3}, plank);
    t.look_at({10.5, 0, -2.2});
    CHECK(t.click() == 0);
    t.set({10, 1, -3}, air);
    t.set({10, -1, -3}, air);
    t.set({10, 0, -4}, stone);
    t.look_at({10.5, 0.5, -3});
    CHECK(t.click() == 0);
    t.set({10, -1, -3}, stone);
    CHECK(t.click() == 2);
}

void two_slabs_fill_a_cell() {
    Test t;
    t.hands.row[0] = slab_low;
    t.look_at({0.5, 0, -2.5});
    CHECK(t.click() == 1 && t.at({0, 0, -3}) == slab_low);
    t.look_at({0.5, 0.5, -2.5});  // on its open top: into the same cell
    CHECK(t.click() == 1 && t.at({0, 0, -3}) == slab_both && t.at({0, 1, -3}) == air);
    t.look_at({0.5, 1, -2.5});  // it is full now, so the next one lies on it
    CHECK(t.click() == 1 && t.at({0, 1, -3}) == slab_low);
    // From the side it stands beside the slab, not in it.
    t.stand({10.5, 0, 0.5});
    t.set({10, 0, -3}, slab_low);
    t.look_at({10.5, 0.3, -2});
    CHECK(t.click() == 1 && t.at({10, 0, -3}) == slab_low && t.at({10, 0, -2}) == slab_low);
    // Against a wall into a cell that holds half already.
    t.stand({10.5, 0, 10.5});
    t.set({10, 1, 7}, stone);
    t.set({10, 1, 8}, slab_low);
    t.look_at({10.5, 1.8, 8});
    CHECK(t.click() == 1 && t.at({10, 1, 8}) == slab_both);
    // The upper half is open below.
    t.set({10, 1, 8}, slab_high);
    t.set({10, 1, 7}, air);
    t.walker.crouching = true;
    t.stand({10.5, 0, 9.5});
    t.walker.body.height = Pace{}.crouched_height;
    t.walker.eyes = Pace{}.crouched_eyes;
    CHECK(t.walker.eye().at.y < 1.4);
    t.look_at({10.5, 1.5, 8.8});
    CHECK(t.click() == 1 && t.at({10, 1, 8}) == slab_both);
    t.walker = {};
    // Other things do not go in, and nobody is walled in who stands on the lower half.
    t.hands.row[1] = plank;
    t.stand({0.5, 0, 0.5});
    t.set({0, 0, 3}, slab_low);
    t.look_at({0.5, 0.5, 3.5});
    t.step({.slot = 1});
    CHECK(t.click() == 1 && t.at({0, 0, 3}) == slab_low && t.at({0, 1, 3}) == plank);
    t.stand({20.5, 0.5, 0.5});
    t.set({20, 0, 0}, slab_low);
    t.step({.slot = 0});
    t.look_at({20.5, 0.5, 0.4});
    CHECK(t.click() == 0 && t.at({20, 0, 0}) == slab_low);
}

void doors_hang_where_they_should() {
    // Whoever looks north has the west on the left.
    const auto place = [](Test& t, double x) {
        t.hands.row[0] = low_shut;
        t.stand({std::floor(x) + 0.5, 0, 0.5});
        t.look_at({x, 0, -2.5});
        CHECK(t.click() >= 2);
        const Int3 low{static_cast<int>(std::floor(x)), 0, -3};
        const bool right = t.at(low) == right_low;
        CHECK(t.at(low) == (right ? right_low : low_shut) && t.at(low + Int3{0, 1, 0}) == (right ? right_up : up_shut));
        return right;
    };
    // Where one aims.
    Test free;
    CHECK(!place(free, 0.3) && place(free, 10.7));
    // A wall on one side calls for it, wherever one aims; walls on both sides leave the choice.
    Test walls;
    walls.set({1, 0, -3}, stone);
    walls.set({9, 1, -3}, stone);
    CHECK(place(walls, 0.3) && !place(walls, 10.7));
    walls.set({19, 0, -3}, stone);
    walls.set({21, 0, -3}, stone);
    CHECK(!place(walls, 20.3));
    // A flower is no wall.
    walls.set({-5, 0, -3}, flower);
    CHECK(!place(walls, -5.7));
    // Two beside each other open away from one another, whichever was first and wherever one aimed.
    for (const double aim : {0.3, 0.7}) {
        for (const double next : {1.3, 1.7, -0.3, -0.7}) {
            Test two;
            place(two, aim);
            CHECK(place(two, next) == (next > 0));
            CHECK(two.at({0, 0, -3}) == (next > 0 ? low_shut : right_low) && two.at({0, 1, -3}) == (next > 0 ? up_shut : right_up));
        }
    }
    // The third beside a pair leaves the pair alone.
    Test three;
    place(three, 0.3);
    place(three, 1.3);
    CHECK(!place(three, 2.3) && place(three, 3.3));
    CHECK(three.at({0, 0, -3}) == low_shut && three.at({1, 0, -3}) == right_low && three.at({2, 0, -3}) == low_shut);
}

void lets_people_out_of_a_door() {
    Test t;
    t.set({0, 0, -3}, low_shut);
    t.set({0, 1, -3}, up_shut);
    Body inside;
    inside.at = spot_of({0.6, 0, -2.95});  // in the opening, where the door is now
    Ground ground(t.world.map, t.world.table);
    CHECK(!is_free(ground, inside.box()));
    Spot before = inside.at;
    int steps = 0;
    for (; !is_free(ground, inside.box()); ++steps) {
        CHECK(steps < 60);
        step_body(ground, inside, {}, {}, kStep);
        for (std::size_t axis = 0; axis < 3; ++axis) {
            CHECK(std::abs(inside.at[axis] - before[axis]) <= grains_of(0.06));  // never a jump
        }
        before = inside.at;
    }
    CHECK(steps > 1);
}

void short_presses_are_not_lost() {
    struct Land {
        const small_world::World* world;
        const CellMap& cells() const { return world->map; }
        const SolidTable& solids() const { return world->table; }
    };
    for (const double frame : {0.001, 1.0 / 60, 0.05}) {
        Test t;
        t.hands.row[0] = plank;
        Player player({0.5, 0, 0.5});
        int deeds = 0;
        const auto go = [&](double seconds, const Wishes& wishes) {
            player.frame(Land{&t.world}, seconds, wishes, [&](const Walker& walker, const Wishes& now) {
                Ground ground(t.world.map, t.world.table);
                step_hands(ground, t.table, t.hands, walker, {}, now, {}, kStep, t.deed);
                CHECK(t.changer.change(t.deed));
                deeds += t.deed.empty() ? 0 : 1;
            });
        };
        const auto wait = [&](double seconds) {
            for (double passed = 0; passed < seconds; passed += frame) {
                go(frame, {});
            }
        };
        go(0, {.turn_up = -0.6F});
        wait(0.2);
        go(frame, {.use = true});
        wait(0.2);
        CHECK(deeds == 1);
        go(frame, {.scroll = 1});
        go(frame, {.scroll = 1});
        wait(0.1);
        CHECK(t.hands.slot == 2);
        go(frame, {.slot = 6});
        wait(0.1);
        CHECK(t.hands.slot == 6);
    }
}

void outlines() {
    Test t;
    const auto of = [&](CellId id) { return outline_of(t.world.table, Seen{.cell = {-5, 2, 3}, .id = id, .side = Side::up, .distance = 0, .at = {}}); };
    CHECK(of(stone).low.x == -5 && of(stone).high.y == 3);
    CHECK(of(slab_high).low.y == 2.5 && of(stair_e).high.y == 3 && of(flower).low.x == -5 + 6.0 / 16);
}

// Whatever hands do, whoever stood free stays free, and every deed is one that the world accepts.
void random_hands_wall_nobody_in() {
    Test t;
    Dice dice;
    for (int i = 0; i < 300; ++i) {
        t.world.at({static_cast<int>(dice.next(12)) - 6, static_cast<int>(dice.next(4)), static_cast<int>(dice.next(12)) - 6}) = static_cast<CellId>(dice.next(stair_w + 1));
    }
    t.world.fill({-1, 0, -1}, {1, 3, 1}, air);
    t.world.pack();
    t.hands.row = {stone, slab_low, stair_n, flower, ladder_s, plank, water, herbs, slab_high};
    int deeds = 0;
    Wishes wishes;
    for (int i = 0; i < 20000; ++i) {
        if (i % 20 == 0) {
            wishes = {.forward = 1, .jump = dice.next(4) == 0, .crouch = dice.next(5) == 0, .strike = dice.next(3) == 0, .use = dice.next(3) != 0, .slot = static_cast<int>(dice.next(9))};
            t.walker.yaw = static_cast<float>(dice.next(628)) / 100;
            t.walker.pitch = static_cast<float>(dice.next(300)) / 100 - 1.5F;
        }
        {
            Ground ground(t.world.map, t.world.table);
            step_walker(ground, t.walker, wishes, {}, {}, kStep);
        }
        deeds += t.step(wishes) > 0 ? 1 : 0;
        Ground after(t.world.map, t.world.table);
        CHECK(is_free(after, t.walker.body.box()));
        if (const Place at = place_of(t.walker.body.at); at.y < -8 || std::abs(at.x) > 8 || std::abs(at.z) > 8) {
            t.stand({0.5, 12, 0.5});
        }
    }
    CHECK(deeds > 200);
}

void numbers_tell_hands_apart() {
    const Hands plain;
    CHECK(numbers_of(plain) == numbers_of(Hands{}));
    const auto differs = [&](auto change) {
        Hands other;
        change(other);
        return numbers_of(other) != numbers_of(plain);
    };
    CHECK(differs([](Hands& h) { h.row[8] = stone; }) && differs([](Hands& h) { h.slot = 1; }) && differs([](Hands& h) { h.struck = 0.1F; }));
    CHECK(differs([](Hands& h) { h.striking.z = -1; }) && differs([](Hands& h) { h.wait = 0.1F; }) && differs([](Hands& h) { h.used = true; }) && differs([](Hands& h) { h.picked = true; }));
}

void bad_tables_are_noticed() {
    const auto bad = [](auto spoil) {
        HandTable table = rules();
        spoil(table);
        return throws<std::invalid_argument>([&] { table.check(); });
    };
    CHECK(!bad([](HandTable&) {}));
    CHECK(bad([](HandTable& t) { t.kinds[1].used = kNames; }));
    CHECK(bad([](HandTable& t) { t.kinds[1].other = {0, 1, 0}; }));
    CHECK(bad([](HandTable& t) { t.kinds[1].forms = 9; }));
    CHECK(bad([](HandTable& t) { t.forms[0][5] = kNames; }));
}

}  // namespace

int main() {
    numbers_tell_hands_apart();
    bad_tables_are_noticed();
    looks_no_further_than_five_metres();
    takes_away();
    puts_down();
    chooses_forms();
    picks();
    doors();
    two_slabs_fill_a_cell();
    doors_hang_where_they_should();
    lets_people_out_of_a_door();
    short_presses_are_not_lost();
    outlines();
    random_hands_wall_nobody_in();
}

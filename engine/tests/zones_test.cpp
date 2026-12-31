// Zones: who comes and who goes, once each, in the right step, however fast they are; the same on any number of threads.
#include "engine/rigid/effects/zones.hpp"

#include <cmath>
#include <print>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60;

BodyId body(World& world, const Solid& solid, Place at, Vec3 velocity = {}, float density = 500) {
    Setup s;
    s.solid = solid, s.where = {at, {}}, s.velocity = velocity, s.density = density;
    return world.add(s);
}
const Solid kBall{.shape = Shape::ball, .half = {0.1f, 0, 0}};

// A ball falls through a zone: it comes when its lower side reaches the upper face, and goes when its upper side has left the lower one.
void test_falls_through() {
    for (const double far : {0.0, 300'000.0}) {
        World world;
        Zones zones;
        const BodyId ball = body(world, kBall, {far, 5, -far});
        const ZoneId zone = zones.add({.half = {1, 0.5f, 1}}, {{far, 2, -far}, {}});
        int came = -1, went = -1;
        for (int i = 1; i <= 90; ++i) {
            world.step(kStep);
            const double y = world.where(ball).at.y;
            for (const ZoneEvent& e : zones.look(world)) {
                CHECK(e.zone == zone && e.who.body == ball && !e.who.is_guest);
                CHECK((e.comes ? came : went) == -1);
                (e.comes ? came : went) = i;
                CHECK(e.comes ? y < 2.6 && y > 2.4 : y < 1.4 && y > 1.2);
            }
            CHECK(zones.inside(zone).size() == (came > 0 && went < 0 ? 1U : 0U));
        }
        CHECK(came > 0 && went > came);
    }
}

// Through a thin finish line within one step, straight and aslant; and beside it, which must not count.
void test_fast() {
    for (const float speed : {5.0f, 60.0f, 400.0f, 1000.0f}) {
        for (const bool beside : {false, true}) {
            World world(Rules{.gravity = {}});
            Zones zones;
            zones.add({.half = {0.01f, 1, 2}}, {{0, 1, 0}, turn_about({0, 1, 0}, 0.4f)});
            body(world, kBall, {-20.03, 1, beside ? 2.5 : 0.3}, {speed, 0, 0});
            int came = 0, went = 0;
            for (int i = 0; i < 600; ++i) {
                world.step(kStep);
                for (const ZoneEvent& e : zones.look(world)) {
                    CHECK(e.comes ? came == went : came == went + 1);  // coming before going
                    ++(e.comes ? came : went);
                }
            }
            CHECK(came == (beside ? 0 : 1) && went == came);
        }
    }
    // What a wall stops has not been behind it.
    World world(Rules{.gravity = {}});
    Zones zones;
    body(world, {.half = {0.05f, 2, 2}}, {0, 0, 0}, {}, 0);
    zones.add({.half = {0.5f, 2, 2}}, {{0.7, 0, 0}, {}});
    body(world, kBall, {-3, 0, 0}, {600, 0, 0});
    for (int i = 0; i < 60; ++i) {
        world.step(kStep);
        CHECK(zones.look(world).empty());
    }
}

// Crates that lie half inside come once and stay, awake and asleep; walls and the floor are never noticed; who is removed goes.
void test_rest() {
    World world;
    Zones zones;
    body(world, {.half = {10, 0.5f, 10}}, {0, -0.5, 0}, {}, 0);
    const BodyId crate = body(world, {.half = {0.5f, 0.5f, 0.5f}}, {0, 0.6, 0}), other = body(world, {.half = {0.5f, 0.5f, 0.5f}}, {0, 0.6, 3});
    const ZoneId zone = zones.add({.half = {1, 1, 5}}, {{1.5 - 1e-4, 0.5, 0}, {}});  // it ends where the crates end, but for a hair
    std::vector<ZoneEvent> all;
    const auto run = [&](int steps) {
        for (int i = 0; i < steps; ++i) {
            world.step(kStep);
            const auto now = zones.look(world);
            all.insert(all.end(), now.begin(), now.end());
        }
    };
    run(300);
    CHECK(world.asleep(crate) && all.size() == 2 && all[0].comes && all[1].comes && all[0].who.body == crate && all[1].who.body == other);
    CHECK(zones.inside(zone).size() == 2);
    world.remove(crate);
    const BodyId next = body(world, {.half = {0.5f, 0.5f, 0.5f}}, {0, 0.6, 0});  // has the same slot
    all.clear(), run(1);
    CHECK(all.size() == 2 && !world.alive(all[0].who.body) && !all[0].comes && all[1].comes && all[1].who.body == next);
    // The zone goes away from them, and is then removed: nobody goes twice.
    zones.move(zone, {{50, 0, 0}, {}});
    all.clear(), run(2);
    CHECK(all.size() == 2 && !all[0].comes && !all[1].comes && zones.inside(zone).empty());
    CHECK(zones.remove(zone) && !zones.remove(zone) && !zones.alive(zone));
    all.clear(), run(2);
    CHECK(all.empty());
    const ZoneId again = zones.add({}, {{50, 0, 0}, {}});
    CHECK(again.slot == zone.slot && !(again == zone) && zones.alive(again) && !zones.alive(zone));
}

// Those who walk are guests: they come and go like bodies, in the order of their names.
void test_guests() {
    World world;
    Zones zones;
    const ZoneId zone = zones.add({.half = {1, 1, 1}}, {});
    const Solid walker{.shape = Shape::capsule, .half = {0.3f, 0.6f, 0}};
    std::vector<int> came;
    for (int i = 0; i < 100; ++i) {
        const double x = -3 + i * 0.06;
        const std::vector<Guest> guests{{.name = 7, .solid = walker, .where = {{x, 0, 0}, {}}, .moved = {0.06f, 0, 0}}, {.name = 3, .solid = walker, .where = {{x, 0, 0.5}, {}}, .moved = {0.06f, 0, 0}}};
        for (const ZoneEvent& e : zones.look(world, guests)) {
            CHECK(e.who.is_guest && e.zone == zone);
            came.push_back(e.comes ? static_cast<int>(e.who.guest) : -static_cast<int>(e.who.guest));
        }
    }
    CHECK((came == std::vector<int>{3, 7, -3, -7}));
}

// Two hundred things fall through and beside twenty zones that stand at any angle: comings and goings add up to who is inside, and they are
// the same with one thread and with eight.
void test_many() {
    const auto run = [](Jobs* jobs) {
        World world;
        Zones zones;
        Dice dice;
        const auto any = [&](double most) { return dice.next(1000) * 0.001 * most; };
        body(world, {.half = {20, 0.5f, 20}}, {0, -0.5, 0}, {}, 0);
        for (int i = 0; i < 200; ++i) {
            const auto size = [&] { return static_cast<float>(0.1 + any(0.4)); };
            const Shape shape = std::array{Shape::box, Shape::ball, Shape::capsule}[static_cast<std::size_t>(i % 3)];
            body(world, {.shape = shape, .half = {size(), size(), size()}}, {any(20) - 10, 2 + any(20), any(20) - 10}, {static_cast<float>(any(8) - 4), 0, static_cast<float>(any(8) - 4)});
        }
        std::vector<ZoneId> ids;
        for (int i = 0; i < 20; ++i) {
            ids.push_back(zones.add({.shape = i % 4 == 0 ? Shape::ball : Shape::box, .half = {static_cast<float>(0.5 + any(2)), 0.7f, 1}}, {{any(20) - 10, any(5), any(20) - 10}, turn_about({0, 1, 0}, static_cast<float>(any(6)))}));
        }
        std::vector<std::uint32_t> told;
        std::vector<int> balance(20);
        for (int step = 0; step < 300; ++step) {
            world.step(kStep, jobs);
            for (const ZoneEvent& e : zones.look(world)) {
                told.insert(told.end(), {static_cast<std::uint32_t>(step), e.zone.slot, e.who.body.slot, e.comes ? 1U : 0U});
                balance[e.zone.slot] += e.comes ? 1 : -1;
            }
            for (std::size_t i = 0; i < ids.size(); ++i) {
                CHECK(balance[i] == static_cast<int>(zones.inside(ids[i]).size()));
            }
        }
        return told;
    };
    Jobs jobs(8);
    const std::vector<std::uint32_t> one = run(nullptr), eight = run(&jobs);
    std::println("20 zones and 200 bodies: {} times somebody came or went", one.size() / 4);
    CHECK(one == eight && one.size() > 400);
}

}  // namespace

int main() {
    test_falls_through();
    test_fast();
    test_rest();
    test_guests();
    test_many();
    std::println("zones: all good");
}

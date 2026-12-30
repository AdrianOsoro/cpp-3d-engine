// Far from the middle of the world everything looks and moves as it does near it: the picture, someone who walks, someone who
// flies, and things with joints. The graphics card has the same test, far_card_test.
#include <algorithm>
#include <cmath>
#include <print>

#include "engine/creatures/creatures.hpp"
#include "engine/draw/software_painter.hpp"
#include "engine/physics/walker.hpp"
#include "engine/tests/far_scene.hpp"
#include "engine/tests/small_world.hpp"
#include "engine/view/flight.hpp"

using namespace engine;
using far_scene::kAway;

namespace {

void same_picture() {
    constexpr int kWidth = 320, kHeight = 180;
    Jobs jobs(4);
    SoftwarePainter first(kWidth, kHeight, jobs);
    const std::vector<far_scene::Picture> near = far_scene::pictures(first, kWidth, kHeight, {});
    for (const int away : kAway) {
        SoftwarePainter painter(kWidth, kHeight, jobs);
        const std::vector<far_scene::Picture> there = far_scene::pictures(painter, kWidth, kHeight, {away, 0, -away});
        for (std::size_t i = 0; i < near.size(); ++i) {
            const std::size_t wrong = far_scene::different(near[i].rgb, there[i].rgb);
            std::println("{:7} {:11} m away: {} sections instead of {}, {} pixels differ", far_scene::kViews[i].name, away, there[i].sections, near[i].sections, wrong);
            CHECK(there[i].sections == near[i].sections && wrong < 20);
        }
    }
}

// Seen in quick, uneven frames, as on a fast screen: whoever shakes would step back now and then.
void same_walk() {
    for (const int away : kAway) {
        const int section = away / kSectionEdge;
        small_world::World near({-1, -1, -1}, {3, 2, 3}), there({section - 1, -1, -section - 1}, {3, 2, 3});
        for (small_world::World* world : {&near, &there}) {
            const Int3 low = world->box.low * kSectionEdge;
            world->fill(low + Int3{0, 31, 0}, low + Int3{95, 31, 95}, small_world::stone);
            world->fill(low + Int3{50, 32, 0}, low + Int3{50, 32, 95}, small_world::stairs);
            world->pack();
        }
        const Place start{2.3, 0, 8.7};
        Player a(start), b({start.x + away, start.y, start.z - away});
        double last = 0;
        for (int frame = 0; frame < 2000; ++frame) {
            const Wishes wishes{.forward = 1, .turn_right = frame == 0 ? 1.57F : 0, .jump = frame % 500 == 499};
            const double seconds = frame % 3 == 0 ? 0.0031 : 0.0072;
            a.frame(near.map, near.table, seconds, wishes);
            b.frame(there.map, there.table, seconds, wishes);
            const Place at = a.eye().at, seen = b.eye().at;
            const double x = seen.x - away, z = seen.z + away;
            CHECK(std::abs(x - at.x) < 1e-6 && seen.y == at.y && std::abs(z - at.z) < 1e-6);
            CHECK(x >= last - 1e-6);
            last = x;
        }
        CHECK(last > start.x + 10);
    }
}

void same_flight() {
    for (const int away : kAway) {
        Flight a, b;
        a.eye = {10.3, 40, -7.1};
        b.eye = {a.eye.x + away, a.eye.y, a.eye.z - away};
        Actions actions;
        actions.forward = 1;
        actions.turn_right = 0.001F;
        for (int frame = 0; frame < 2000; ++frame) {
            a.step(actions, 0, false, 0.0071);
            b.step(actions, 0, false, 0.0071);
            CHECK(std::abs(b.eye.x - away - a.eye.x) < 1e-3 && std::abs(b.eye.z + away - a.eye.z) < 1e-3);
        }
    }
}

// They choose their way by chance, but by the same chance in both places.
void same_creatures() {
    for (const int away : kAway) {
        const int section = away / kSectionEdge;
        small_world::World near({-2, -1, -2}, {4, 2, 4}), there({section - 2, -1, -section - 2}, {4, 2, 4});
        std::vector<Place> ends[2];
        for (const bool far : {false, true}) {
            small_world::World& world = far ? there : near;
            const Int3 low = world.box.low * kSectionEdge;
            world.fill(low + Int3{0, 31, 0}, low + Int3{127, 31, 127}, small_world::stone);
            world.pack();
            const Place middle{far ? static_cast<double>(away) : 0, 0, far ? -static_cast<double>(away) : 0};
            Things things;
            Jobs jobs(4);
            Creatures creatures(things, jobs);
            std::vector<Thing> all;
            for (int i = 0; i < 40; ++i) {
                all.push_back(creatures.make({middle.x + i % 8 * 3 - 12, 0, middle.z + i / 8 * 3 - 8}, static_cast<float>(i), static_cast<std::uint32_t>(i + 1)));
            }
            Body player;
            player.at = spot_of({middle.x, 20, middle.z});
            for (int step = 0; step < 600; ++step) {
                creatures.step(world.map, world.table, player);
            }
            for (const Thing one : all) {
                const Pose* const pose = things.get<Pose>(one);
                CHECK(pose != nullptr);
                ends[far ? 1 : 0].push_back({pose->at.x - middle.x, pose->at.y, pose->at.z - middle.z});
            }
        }
        for (std::size_t i = 0; i < ends[0].size(); ++i) {
            const Place a = ends[0][i], b = ends[1][i];
            CHECK(std::hypot(a.x - b.x, a.y - b.y, a.z - b.z) < 1e-6);
        }
    }
}

}  // namespace

int main() {
    same_walk();
    same_flight();
    same_creatures();
    same_picture();
    std::println("far away: all good");
}

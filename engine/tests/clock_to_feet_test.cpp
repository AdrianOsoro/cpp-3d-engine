// The time of a frame, from the clock to someone who walks and someone who flies, on computers and clocks of all kinds. The floor
// is one cell thick, and under it is nothing: whoever is moved too far at once falls out of the world.
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <print>

#include "engine/base/frame_pace.hpp"
#include "engine/physics/walker.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tests/small_world.hpp"
#include "engine/view/flight.hpp"

using namespace engine;

namespace {

constexpr double kStep = 1.0 / 60;
constexpr float kRound = 0.9F;  // radians a second: they walk in circles and stay on the floor

struct Loop {
    small_world::World world;
    FramePace pace;
    Player player{{0.5, 0, 0.5}};
    Flight flight;
    double now = 5000, walked = 0, world_time = 0;

    Loop() {
        world.fill({-32, -1, -32}, {31, -1, 31}, small_world::stone);
        world.pack();
        pace.next(now);
        player.frame(world.map, world.table, 0.1, {});  // the first step tells it that there is ground
        for (int i = 0; i < 60; ++i) {
            step(kStep);  // until it runs at full speed
        }
        walked = world_time = 0;
    }
    void step(double passed) {
        now += passed;
        const FramePace::Frame frame = pace.next(now);
        CHECK(frame.world >= 0 && frame.world <= FramePace::kLongestStep && (passed < 0 || frame.world <= passed + 1e-9));
        const Place before = place_of(player.walker().body.at), above = flight.eye;
        const auto turn = static_cast<float>(frame.world) * kRound;
        player.frame(world.map, world.table, frame.world, {.forward = 1, .turn_right = turn, .run = true});
        Actions actions;
        actions.forward = 1;
        actions.turn_right = turn;
        flight.step(actions, 0, false, frame.world);
        const Place after = place_of(player.walker().body.at);
        const double way = std::hypot(after.x - before.x, after.z - before.z);
        CHECK(after.y == 0 && player.walker().body.on_ground);
        CHECK(way <= 7.01 * (FramePace::kLongestStep + kStep));  // running, and at most one step more than the frame is long
        CHECK(std::hypot(flight.eye.x - above.x, flight.eye.z - above.z) <= flight.speed * FramePace::kLongestStep * 1.01 && std::abs(flight.eye.y - above.y) < 1);
        walked += way;
        world_time += frame.world;
    }
};

void every_computer() {
    struct Computer {
        const char* name;
        std::function<double(int)> frame;  // seconds; less than 0 where the clock is put back
        double seconds;
        bool keeps_up;  // the world is as quick as the clock
    };
    Dice dice;
    for (const Computer& one : {
             Computer{"20,000 frames a second", [](int) { return 0.00005; }, 5, true},
             Computer{"60 frames a second", [](int) { return kStep; }, 60, true},
             Computer{"11 frames a second", [](int) { return 1 / 11.0; }, 60, true},
             Computer{"a frame in half a second", [](int) { return 0.5; }, 60, false},
             Computer{"a frame in five seconds", [](int) { return 5.0; }, 300, false},
             Computer{"asleep for five seconds again and again", [](int i) { return i % 100 == 99 ? 5.0 : kStep; }, 60, false},
             Computer{"asleep for a year", [](int i) { return i == 100 ? 3.2e7 : kStep; }, 3.2e7 + 20, false},
             Computer{"any length", [&](int) { return dice.next(90) / 1000.0; }, 60, true},
             Computer{"a clock that is put back", [](int i) { return i % 100 == 99 ? -3600.0 : kStep; }, -36000, false},
             Computer{"a clock that stands still", [](int i) { return i % 2 == 0 ? 0 : 2 * kStep; }, 60, true},
         }) {
        Loop loop;
        const double start = loop.now;
        int frames = 0;
        for (; one.seconds > 0 ? loop.now - start < one.seconds : loop.now - start > one.seconds; ++frames) {
            loop.step(one.frame(frames));
        }
        std::println("{}: {} frames, the world went on for {:.1f} s, and someone ran {:.1f} m", one.name, frames, loop.world_time, loop.walked);
        CHECK(std::abs(loop.walked - 7 * loop.world_time) < 0.02 * 7 * loop.world_time + 1);  // nobody stops, and nobody makes up for lost time
        CHECK(!one.keeps_up || std::abs(loop.world_time - (loop.now - start)) < 1e-6);
        CHECK(loop.world_time > 0.9 * FramePace::kLongestStep * std::min(frames, 10));
    }
}

// Whoever calls it without FramePace.
void odd_lengths() {
    Loop loop;
    for (const double seconds : {-1.0, std::nan(""), 1e300, std::numeric_limits<double>::infinity(), 0.0, 1e-300}) {
        const Place before = loop.player.eye().at;
        loop.player.frame(loop.world.map, loop.world.table, seconds, {.forward = 1});
        const Place after = loop.player.eye().at;
        CHECK(std::hypot(after.x - before.x, after.z - before.z) < 1.5 && after.y == before.y);
    }
}

}  // namespace

int main() {
    every_computer();
    odd_lengths();
    std::println("from the clock to the feet: all good");
}

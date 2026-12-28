// Puts a few hundred moving things on a server, measures its ticks, and checks that they are gone afterwards:
//   test_life X,Y,Z [SECONDS]   round this place, whose chunks must be loaded
//   test_life --left            fails if anything is left on the server
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <numbers>
#include <print>
#include <string>
#include <string_view>
#include <thread>

#include "life/traffic.hpp"
#include "life/vehicles.hpp"
#include "net/life_bridge.hpp"

namespace {

constexpr int kVehicles = 160, kMobs = 200;
constexpr std::string_view kTypes[]{"villager", "mannequin", "cow", "sheep", "wolf", "horse", "chicken", "wandering_trader"};

double milliseconds(std::chrono::microseconds time) { return std::chrono::duration<double, std::milli>(time).count(); }

bool all(const std::vector<bool>& done, std::size_t count) {
    return done.size() == count && std::ranges::all_of(done, [](bool one) { return one; });
}

int left() {
    const ServerStatus status = LifeBridge().status();
    std::println("left on the server: {} things, {} entities", status.things, status.entities);
    return status.things == 0 && status.entities == 0 ? 0 : 1;
}

int load(const Spot& middle, double seconds) {
    LifeBridge bridge;
    const Fleet fleet = make_fleet();
    bridge.define_models(fleet.models);
    // Everything goes round in circles, each at its own distance.
    const auto place = [&](int i, double time) {
        const double radius = 8 + i % 60, speed = i % 2 == 0 ? 6 : 1.4;
        const double angle = i * 2.4 + time * speed / radius;
        return Step{static_cast<ThingId>(i + 1), {middle.x + std::cos(angle) * radius, middle.y, middle.z + std::sin(angle) * radius}, yaw_of(-std::sin(angle), std::cos(angle)), 0};
    };
    Orders orders;
    for (int i = 0; i < kVehicles + kMobs; ++i) {
        const Step s = place(i, 0);
        if (i < kVehicles) {
            orders.models.push_back({s.id, static_cast<std::uint16_t>(static_cast<std::size_t>(i) % fleet.models.size()), s.to, s.yaw, 0});
        } else {
            orders.mobs.push_back({s.id, std::string(kTypes[static_cast<std::size_t>(i) % std::size(kTypes)]), Mind::none, "", s.to, s.yaw});
        }
    }
    const Answers spawned = bridge.carry_out(orders, 3);
    if (!all(spawned.models, orders.models.size()) || !all(spawned.mobs, orders.mobs.size())) {
        std::println(stderr, "not everything appeared; is the ground 70 blocks around loaded?");
        const auto missing = [](const std::vector<bool>& done, std::size_t i) { return i >= done.size() || !done[i]; };
        for (std::size_t i = 0; i < orders.models.size(); ++i) {
            if (missing(spawned.models, i)) {
                std::println(stderr, "  vehicle at {:.0f} {:.0f} {:.0f}", orders.models[i].at.x, orders.models[i].at.y, orders.models[i].at.z);
            }
        }
        for (std::size_t i = 0; i < orders.mobs.size(); ++i) {
            if (missing(spawned.mobs, i)) {
                std::println(stderr, "  {} at {:.0f} {:.0f} {:.0f}", orders.mobs[i].type, orders.mobs[i].at.x, orders.mobs[i].at.y, orders.mobs[i].at.z);
            }
        }
        return 1;
    }
    const ServerStatus before = bridge.status();
    std::println("{} things of {} entities", before.things, before.entities);
    const auto start = std::chrono::steady_clock::now();
    int steps = 0;
    for (double time = 0; time < seconds; time += 0.1) {
        Orders moves;
        for (int i = 0; i < kVehicles + kMobs; ++i) {
            moves.steps.push_back(place(i, time));
        }
        if (!all(bridge.carry_out(moves, 3).steps, moves.steps.size())) {
            std::println(stderr, "something could not be moved after {:.1f} s", time);
            return 1;
        }
        ++steps;
        std::this_thread::sleep_until(start + std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(time + 0.1)));
    }
    // Are they where they were sent?
    Orders where;
    for (int i = 0; i < kVehicles + kMobs; ++i) {
        where.where.push_back(static_cast<ThingId>(i + 1));
    }
    const Answers places = bridge.carry_out(where, 3);
    double worst = 0;
    for (std::size_t i = 0; i < places.places.size(); ++i) {
        const Spot expected = place(static_cast<int>(i), (steps - 1) * 0.1).to;
        const Whereabouts& found = places.places[i];
        worst = std::max(worst, found.presence == Presence::gone ? 1e9 : std::hypot(found.at.x - expected.x, found.at.z - expected.z));
    }
    const ServerStatus status = bridge.status();
    const double real = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::println("moved them {} times in {:.1f} s: {} ticks ({:.1f} a second), {:.2f} ms on average, {:.1f} ms at worst; at most {:.2f} blocks from where they should be", steps, real, status.ticks,
                 status.ticks / real, milliseconds(status.average_tick), milliseconds(status.slowest_tick), worst);
    return worst < 1 && milliseconds(status.average_tick) < 50 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const std::string_view first = argc > 1 ? argv[1] : "";
        if (first == "--left") {
            return left();
        }
        Spot middle;
        if (std::sscanf(std::string(first).c_str(), "%lf,%lf,%lf", &middle.x, &middle.y, &middle.z) != 3) {
            std::println(stderr, "usage: test_life X,Y,Z [SECONDS] | test_life --left");
            return 2;
        }
        return load(middle, argc > 2 ? std::stod(argv[2]) : 20);
    } catch (const std::exception& error) {
        std::println(stderr, "failed: {}", error.what());
        return 1;
    }
}

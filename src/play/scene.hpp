// What the rest of the living world shows to the part that players play with, in each step.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "life/network.hpp"
#include "life/traffic.hpp"
#include "life/walkways.hpp"

namespace play {

// Anybody who can be clicked. `role` is what they do for a living, as the names in core/posts.hpp or a villager's
// profession; empty for those who just walk about.
struct Somebody {
    ThingId id = 0;
    std::string type;
    std::string role;
    Spot at;
    bool child = false;
    bool open = true;  // whoever sells is at work now
};

struct ParkedCar {
    ThingId id = 0;
    int kind = 0;
    std::uint16_t look = 0;
    Body body;
};

struct PlayScene {
    double now = 0;      // seconds; half steps lie between two of Life's
    bool whole = true;   // false for a half step, in which only what players steer moves
    const std::vector<Viewer>& viewers;
    const std::vector<Somebody>& people;
    const std::vector<ParkedCar>& parked;
    Traffic& traffic;
    const Network& network;
    const Walkways& walkways;
    std::function<ThingId(ThingId)> take_ids;
    std::function<void(ThingId)> give_up_parked;        // it belongs to us from now on
    std::function<bool(double, double)> is_built;
    std::function<bool(double, double)> on_roadway;
};

}  // namespace play

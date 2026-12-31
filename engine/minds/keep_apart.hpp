// Many who walk about without running into each other. Each says where they are and how they would like to go, and is told how to go instead. It knows no
// world: neither walls nor heights. Whoever moves them says who can meet at all, and their legs stop at walls.
//
// It is ORCA ("Reciprocal n-Body Collision Avoidance", van den Berg, Guy, Lin and Manocha, 2011): with each neighbour there is a set of speeds with which
// the two would meet within the next seconds, and each of them does half of what it takes to leave it. So both step aside once, and not to and fro.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/base/maths.hpp"

namespace engine {

struct Vec2 {
    float x = 0, z = 0;
    friend bool operator==(const Vec2&, const Vec2&) = default;
};

struct Passer {
    Place at;               // of the feet
    Vec2 velocity;          // now, metres a second
    Vec2 wished;
    float radius = 0.3F, height = 1.8F;
    float fastest = 2;      // metres a second
    bool gives_way = true;  // false: a car, or the player. The others do all of it
};

struct KeepApart {
    float looks = 6;           // metres: whoever is farther away does not matter
    float seconds = 2;         // so far ahead nobody shall meet
    std::size_t most = 12;     // neighbours that count, the nearest
    float spare = 0.05F;       // metres between two that pass
    float to_the_left = 0.15F; // radians by which one turns aside from who is in the way. Without it two who meet head on stand there for good
};

// For each of them the velocity to walk with in this step, in `out`. The same on any number of threads.
void keep_apart(std::span<const Passer> all, const KeepApart& rules, float step_seconds, Jobs& jobs, std::vector<Vec2>& out);

}  // namespace engine

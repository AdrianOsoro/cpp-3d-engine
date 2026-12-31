// An explosion: one sudden push, away from a point, on all that it can see.
//
// The blast is a wave that presses on every surface it meets. So each body's surface is cut into patches, and each patch that faces the blast,
// with nothing between, is pushed straight inwards. The rest follows from that alone: a wall shelters who stands behind it, a crate that is hit
// low tips over, and of two crates of one size the lighter one flies farther.
//
// How hard: in open air the push on each square metre falls as 1 / distance ("Hopkinson's scaling", of which the far part of every table of blasts
// is made). That never ends, so it is faded out until it is nothing at `reach`.
#pragma once

#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/rigid/world/world.hpp"

namespace engine::rigid {

struct Explosion {
    Place at;               // a little above the ground, not in it: inside a body it does not push that one, and nothing of it shelters
    float strength = 1000;  // newton seconds on each square metre that faces it a metre away. 1000 throws a wooden crate of 1 m at almost 2 m/s
    float reach = 10;       // metres
    float core = 0.5f;      // metres: nearer than this it grows no stronger
};

struct Blown {
    BodyId body;
    Vec3 push;       // newton seconds, all together
    float seen = 0;  // 0 to 1: how much of the side towards it was not sheltered, for how badly someone is hurt
};

// On a square metre at that distance, in newton seconds.
float blast(const Explosion& explosion, float metres);

// Between two steps. Pushes and wakes all it reaches, and says whom, in the order of the bodies. The same with any number of threads.
std::vector<Blown> explode(World& world, const Explosion& explosion, Jobs* jobs = nullptr);

}  // namespace engine::rigid

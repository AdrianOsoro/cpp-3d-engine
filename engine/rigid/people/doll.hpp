// Someone who falls: bones that hang together as those of a body do ("ragdoll"). A game that lets a figure go puts a doll in its place, and then reads
// from each bone where that part of the figure is.
//
//   const DollPlan plan = person(1.75f, 75);
//   const Doll doll = add(world, plan, {{0, 0, 0}, looking(turn, 0)}, velocity);   // its feet at 0 0 0
//
// A plan is only a list, so a dog, a crane or a puppet is one as well.
#pragma once

#include <string>
#include <vector>

#include "engine/rigid/world/world.hpp"

namespace engine::rigid {

struct Bone {
    std::string name;
    Solid solid;
    Vec3 middle;        // from the place of the whole doll
    Quat turn{};
    float density = 1000;
    int on = -1;        // an earlier bone that it hangs on, or none
    // How it hangs there. `a` and `b` stay empty, and `at` counts from the place of the whole doll.
    JointSetup joint{};
};
struct DollPlan {
    std::vector<Bone> bones;
};

// Standing upright and looking north, arms down: 16 bones. `stiff`: how much it holds itself, 1 as someone who is dazed, 0 as a cloth.
DollPlan person(float height = 1.75f, float kilos = 75, float stiff = 1);

struct Doll {
    std::vector<BodyId> bones;    // in the order of the plan
    std::vector<JointId> joints;  // of each bone the one it hangs on; those that hang on none have one that is not alive
};
// Throws std::invalid_argument if a bone hangs on one that does not come before it. Then nothing was added.
Doll add(World& world, const DollPlan& plan, const Transform& where, Vec3 velocity = {});
void remove(World& world, const Doll& doll);  // what is still there of it

}  // namespace engine::rigid

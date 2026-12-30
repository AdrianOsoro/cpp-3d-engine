// Puts the end of a limb where it has to be: a foot onto a step, a hand to a handle ("inverse kinematics"). Two bones and three sides of a triangle, so the
// answer is reckoned at once and not searched.
#pragma once

#include <cstdint>
#include <span>

#include "engine/animation/skeleton.hpp"

namespace engine {

struct Limb {
    std::uint32_t upper, lower, end;  // thigh, shin and foot; or upper arm, forearm and hand. Each hangs from the one before
};
// Turns the two bones so that the end lies at `goal`, or as near as they are long. `bends`: the way in which the knee or the elbow points. Both as seen from
// the model. `share`: how much of it, from 0 (as it was) to 1. The end looks the same way as before. `stance` and `stood` (see stand()) are right afterwards,
// with all that hangs from the limb.
void reach(const Skeleton& skeleton, Limb limb, Vec3 goal, Vec3 bends, float share, std::span<BonePose> stance, std::span<BonePose> stood);

}  // namespace engine

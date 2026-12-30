// Puts the end of a limb where it has to be: a foot onto a step, a hand to a handle ("inverse kinematics"). Two bones and three sides of a triangle, so the
// answer is reckoned at once and not searched. Feet does it for all feet of somebody, on any ground.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "engine/animation/skeleton.hpp"

namespace engine {

struct Limb {
    std::uint32_t upper, lower, end;  // thigh, shin and foot; or upper arm, forearm and hand. Each hangs from the one before
};
// Turns the two bones so that the end lies at `goal`, or as near as they are long. `bends`: the way in which the knee or the elbow points. Both as seen from
// the model. `share`: how much of it, from 0 (as it was) to 1. The end looks the same way as before. `stance` and `stood` (see stand()) are right afterwards,
// with all that hangs from the limb.
void reach(const Skeleton& skeleton, Limb limb, Vec3 goal, Vec3 bends, float share, std::span<BonePose> stance, std::span<BonePose> stood);

// Movements are made for level ground. This puts each foot as much higher or lower as the ground under it is, turns the sole with it, and lets the hips
// down as far as the lowest foot asks for: so somebody stands with one foot on a kerb, and climbs stairs without treading on air.
//   stand(skeleton, stance, stood);
//   for each foot: look for the ground under stood[foot].at
//   feet.stand_on(grounds, share, seconds, stance, stood);
class Feet {
public:
    struct Ground {
        float high = 0;         // metres above the model's own ground, which is at 0
        Vec3 side{0, 1, 0};     // where it faces, as seen from the model
    };
    // The model's front looks to -z, and that is where knees bend. The skeleton has to outlive it.
    Feet(const Skeleton& skeleton, std::uint32_t hips, std::span<const Limb> legs);

    // `share`: 0 in the air, 1 on the ground, and it goes from one to the other softly. The same for ground that changes at once, such as the edge of a
    // step. `stood` belongs to `stance`, and both are right afterwards.
    void stand_on(std::span<const Ground> grounds, float share, float seconds, std::span<BonePose> stance, std::span<BonePose> stood);

    static constexpr float kFarthest = 0.5F;  // metres up or down: what is farther away is not under this foot

private:
    struct Foot {
        Limb leg;
        float high = 0, sole = 0;  // where it is put now; and how high the ankle is when it stands on level ground
        Vec3 side{0, 1, 0};
        Vec3 goal{};
    };
    const Skeleton* skeleton_;
    std::uint32_t hips_;
    std::vector<Foot> feet_;
    float share_ = 0, lower_ = 0;  // how far down the hips are
};

}  // namespace engine

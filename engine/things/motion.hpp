// Where things are and how they move on. The world moves in steps of equal length, however fast pictures are drawn: only so
// is the result the same on every machine. A picture falls between two steps and shows things on their way.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "engine/base/maths.hpp"
#include "engine/base/rotation.hpp"
#include "engine/things/things.hpp"

namespace engine {

// Where a thing is and which way it is turned, in any direction.
using Pose = Transform;
// Of what stands or walks. Angles in radians: with turn 0 it looks north (-z), with a quarter turn east (+x). `tilt` lifts its front.
inline Pose posed(Place at, float turn, float tilt = 0) { return {at, looking(turn, tilt)}; }
inline Vec3 ahead(const Pose& pose) { return turned(pose.turn, {0, 0, -1}); }
// The other way round: which way on the compass it looks, -pi to pi, however it leans.
inline float compass(const Pose& pose) {
    const Vec3 way = ahead(pose);
    return std::atan2(way.x, -way.z);
}

// Numbers that move the parts of a model: metres gone, how far the doors are open... What each means says the model.
inline constexpr std::size_t kDrives = 4;
struct Drives {
    std::array<float, kDrives> value{};
};

// How a thing was one step ago. Without it, a thing is drawn where it is now, and jumps from step to step.
struct Before {
    Pose pose;
    Drives drives;
};

// First in every step. A thing that is set down somewhere else must have its Before set as well, or it is seen flying there.
inline void remember(Things& things, Jobs& jobs) {
    things.each<const Pose, Before>(jobs, [](const Pose& pose, Before& before) { before.pose = pose; });
    things.each<const Drives, Before>(jobs, [](const Drives& drives, Before& before) { before.drives = drives; });
}

// `part` is 0 at the step before and 1 now. For a Pose it is in base/rotation.hpp: it turns the shorter way round.
inline Drives between(const Drives& before, const Drives& now, float part) {
    Drives out;
    for (std::size_t i = 0; i < kDrives; ++i) {
        out.value[i] = before.value[i] + (now.value[i] - before.value[i]) * part;
    }
    return out;
}

// Turns the time between pictures into whole steps.
class StepClock {
public:
    explicit StepClock(double step_seconds, int most_steps = 5) : step_(step_seconds), most_(most_steps) {}

    // How many steps to do now. After a long pause it is not more than `most_steps`: the world then falls behind instead of
    // taking longer and longer to catch up.
    int steps_for(double seconds) {
        waiting_ += std::max(0.0, seconds);
        const int steps = static_cast<int>(std::min(std::floor(waiting_ / step_), static_cast<double>(most_)));
        waiting_ = std::min(waiting_ - steps * step_, step_);
        return steps;
    }
    // Where the picture lies between the last two steps: 0..1.
    float part() const { return static_cast<float>(std::clamp(waiting_ / step_, 0.0, 1.0)); }
    double step_seconds() const { return step_; }

private:
    double step_, waiting_ = 0;
    int most_;
};

}  // namespace engine

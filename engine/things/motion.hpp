// Where things are and how they move on. The world moves in steps of equal length, however fast pictures are drawn: only so
// is the result the same on every machine. A picture falls between two steps and shows things on their way.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "engine/base/maths.hpp"
#include "engine/things/things.hpp"

namespace engine {

// Angles in radians. With turn 0 a thing looks north (-z), with a quarter turn east (+x). `tilt` lifts its front.
struct Pose {
    Place at;
    float turn = 0, tilt = 0;
};
inline Vec3 ahead(const Pose& pose) {
    return {std::sin(pose.turn) * std::cos(pose.tilt), std::sin(pose.tilt), -std::cos(pose.turn) * std::cos(pose.tilt)};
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

// `part` is 0 at the step before and 1 now. Turns go the shorter way round.
inline float between_angles(float before, float now, float part) {
    constexpr float kRound = 2 * std::numbers::pi_v<float>;
    return before + std::remainder(now - before, kRound) * part;
}
inline Pose between(const Pose& before, const Pose& now, float part) {
    const auto p = static_cast<double>(part);
    const auto mix = [&](double a, double b) { return a + (b - a) * p; };
    return {{mix(before.at.x, now.at.x), mix(before.at.y, now.at.y), mix(before.at.z, now.at.z)},
            between_angles(before.turn, now.turn, part), between_angles(before.tilt, now.tilt, part)};
}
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

// Turns frames of any length into steps of one length. A world that moves on by whatever a frame took would let a fast
// computer jump higher than a slow one, and nothing could be repeated. So the world moves in equal steps, and pictures are
// drawn between the last two of them.
#pragma once

#include <algorithm>

namespace engine {

class FixedSteps {
public:
    // After a long halt at most `most` steps are made up for: otherwise a computer that needs longer for a step than the step
    // lasts would fall behind further and further.
    explicit FixedSteps(double seconds = 1.0 / 60, int most = 8) : step_(seconds), most_(most) {}

    // How many steps to take now that a frame of that many seconds has passed.
    int add(double seconds) {
        waiting_ += std::max(seconds, 0.0);
        const int steps = static_cast<int>(std::min(waiting_ / step_, static_cast<double>(most_)));
        waiting_ = std::min(waiting_ - steps * step_, step_);
        return steps;
    }
    double step() const { return step_; }
    // How far the picture is on its way from the step before the last one (0) to the last one (1).
    double share() const { return waiting_ / step_; }

private:
    double step_, waiting_ = 0;
    int most_;
};

}  // namespace engine

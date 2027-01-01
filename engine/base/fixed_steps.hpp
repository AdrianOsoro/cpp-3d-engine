// Turns frames of any length into steps of one length. A world that moves on by whatever a frame took would let a fast
// computer jump higher than a slow one, and nothing could be repeated. So the world moves in equal steps, and pictures are
// drawn between the last two of them.
#pragma once

#include <algorithm>

namespace engine {

class FixedSteps {
public:
    // At most `most` steps are made up for at once: otherwise a computer that needs longer for a step than the step lasts would
    // fall behind further and further.
    explicit FixedSteps(double seconds = 1.0 / 60, int most = 8) : step_(seconds), most_(most) {}

    // How many steps to take now that a frame of that many seconds has passed. When the limit is reached, after a long halt or
    // on a computer that is too slow, all time that is left over is dropped, and dropped() counts it: the world goes on from now. A frame that says it
    // took less than nothing, or no number at all, counts as none.
    int add(double seconds) {
        waiting_ += seconds > 0 ? seconds : 0;
        if (waiting_ >= most_ * step_) {
            dropped_ += waiting_ - most_ * step_;
            waiting_ = 0;
            return most_;
        }
        const int steps = static_cast<int>(waiting_ / step_);
        waiting_ = std::max(waiting_ - steps * step_, 0.0);
        return steps;
    }
    // For tests and measurements: exactly so many steps, however long that takes. Nothing is dropped, and no time counts as having passed.
    template <typename Step>
    void run(int steps, const Step& step) const {
        for (int i = 0; i < steps; ++i) {
            step(step_);
        }
    }
    double step() const { return step_; }
    double dropped() const { return dropped_; }  // seconds that the world did not go on by, since the start
    // How far the picture is on its way from the step before the last one (0) to the last one (1).
    double share() const { return waiting_ / step_; }

private:
    double step_, waiting_ = 0, dropped_ = 0;
    int most_;
};

}  // namespace engine

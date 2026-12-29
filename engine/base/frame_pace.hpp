// The time of the main loop: when the next frame may begin, and how far the world moves on in it. It asks no clock itself but is
// told the time, so that tests can let a computer sleep for a year.
#pragma once

#include <algorithm>
#include <chrono>
#include <thread>

namespace engine {

class FramePace {
public:
    static constexpr double kHalt = 0.1;  // seconds. After a longer frame someone would be thrown far away

    struct Frame {
        double passed = 0;    // seconds since the last frame, as they were
        double world = 0;     // how far the world moves on: never more than kHalt, never back
        bool halted = false;  // the computer slept, the window was hidden, or something was loaded: says nothing about its speed
    };

    // At most so many frames a second; 0 is no limit.
    void limit_to(double frames_a_second) {
        const double period = frames_a_second > 0 ? 1 / frames_a_second : 0;
        if (period != period_) {
            period_ = period;
            due_ = -1;
        }
    }
    // Seconds to wait before the frame begins. Ask once for each frame, before the player's keys are read, so that waiting makes
    // no answer late. A frame that comes a little late is made up for by the next, so the average is right; after a long one the
    // beat begins anew, and no frames come in a burst.
    double wait(double now) {
        if (period_ <= 0) {
            return 0;
        }
        const double next = due_ + period_;
        due_ = due_ < 0 || next < now - period_ || next > now + period_ ? now : next;
        return std::max(0.0, due_ - now);
    }
    // At the start of each frame. The first one takes no time.
    Frame next(double now) {
        const double passed = last_ < 0 ? 0 : std::max(0.0, now - last_);
        last_ = now;
        return {passed, std::min(passed, kHalt), passed >= kHalt};
    }

private:
    double period_ = 0, due_ = -1, last_ = -1;  // times are never less than 0, so -1 is none
};

// The system wakes a sleeper late by a fraction of a millisecond, or more on a busy computer. So it sleeps not quite as long and
// looks at the clock for the rest.
inline void sleep_exactly(double seconds) {
    using Clock = std::chrono::steady_clock;
    constexpr double kAwake = 0.0005;
    const auto until = Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(std::max(0.0, seconds)));
    if (seconds > kAwake) {
        std::this_thread::sleep_for(std::chrono::duration<double>(seconds - kAwake));
    }
    while (Clock::now() < until) {
        std::this_thread::yield();
    }
}

}  // namespace engine

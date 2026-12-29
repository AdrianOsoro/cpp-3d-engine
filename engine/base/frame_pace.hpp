// The time of the main loop: when the next frame may begin, and how far the world moves on in it. It asks no clock itself but is
// told the time, so that tests can let a computer sleep for a year.
#pragma once

#include <algorithm>
#include <chrono>
#include <ctime>
#include <optional>
#include <thread>
#include <utility>

namespace engine {

class FramePace {
public:
    static constexpr double kLongestStep = 0.1;  // seconds. After a longer one someone would be thrown far away
    static constexpr double kNoFrame = 1;        // seconds. What takes longer than this was no frame, unless the next is as long

    struct Frame {
        double passed = 0;    // seconds since the last frame, as they were
        double world = 0;     // how far the world moves on: never more than kLongestStep, never back
        bool halted = false;  // everything stood still for a reason of its own: says nothing about how fast the computer is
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
    // At the start of each frame. The first one takes no time. `excused`: since the last call the window was hidden, the computer
    // slept or a world was opened. Any other long frame counts as what it is, a slow one, and a row of them is a slow computer.
    // Only a single one of more than kNoFrame is taken for a halt that nobody told us of.
    Frame next(double now, bool excused = false) {
        const double passed = last_ < 0 ? 0 : std::max(0.0, now - last_);
        last_ = now;
        const bool no_frame = passed > kNoFrame, alone = !std::exchange(no_frame_before_, no_frame);
        return {passed, std::min(passed, kLongestStep), excused || (no_frame && alone)};
    }

private:
    double period_ = 0, due_ = -1, last_ = -1;  // times are never less than 0, so -1 is none
    bool no_frame_before_ = false;
};

// Tells whether the computer has slept. One of the system's clocks goes on in the meantime and the other does not.
class SleepWatch {
public:
    // Since the last call. Where the system has no such clocks it is always false.
    bool slept() {
#ifdef CLOCK_BOOTTIME
        const auto read = [](clockid_t clock) {
            timespec at{};
            clock_gettime(clock, &at);
            return static_cast<double>(at.tv_sec) + static_cast<double>(at.tv_nsec) * 1e-9;
        };
        const double awake = read(CLOCK_MONOTONIC);
        return slept(awake, read(CLOCK_BOOTTIME));
#else
        return false;
#endif
    }
    bool slept(double awake, double all) {
        const double asleep = all - awake, before = asleep_.value_or(asleep);
        asleep_ = asleep;
        return asleep - before > kNap;
    }

private:
    static constexpr double kNap = 0.05;  // seconds: the two clocks are read one after the other
    std::optional<double> asleep_;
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

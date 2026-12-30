// How long things take. A game is as smooth as its slowest frames, so the average alone says too little.
#pragma once

#include <algorithm>
#include <span>
#include <array>
#include <chrono>
#include <cstddef>

namespace engine {

class Stopwatch {
public:
    double seconds() const { return std::chrono::duration<double>(Clock::now() - start_).count(); }
    double milliseconds() const { return seconds() * 1000; }
    void restart() { start_ = Clock::now(); }

private:
    using Clock = std::chrono::steady_clock;  // never jumps when the computer's clock is set
    Clock::time_point start_ = Clock::now();
};

struct FrameTimes {
    double average = 0, slow = 0, worst = 0;  // seconds; one frame in a hundred takes longer than `slow`
    std::size_t frames = 0;
};

// Remembers the last few seconds of frames.
class FrameTimer {
public:
    // Call once in each frame. Returns the seconds since the last call, which is how far the world has to move on.
    double next_frame() {
        const double seconds = watch_.seconds();
        watch_.restart();
        add(seconds);
        return seconds;
    }
    void add(double seconds) {
        kept_[next_] = seconds;
        next_ = (next_ + 1) % kept_.size();
        used_ = std::min(used_ + 1, kept_.size());
    }
    FrameTimes times() const {
        FrameTimes out;
        out.frames = used_;
        if (used_ == 0) {
            return out;
        }
        std::array<double, kFrames> sorted = kept_;
        const auto end = sorted.begin() + static_cast<std::ptrdiff_t>(used_);
        std::sort(sorted.begin(), end);
        for (std::size_t i = 0; i < used_; ++i) {
            out.average += sorted[i] / static_cast<double>(used_);
        }
        out.slow = sorted[(used_ - 1) * 99 / 100];
        out.worst = sorted[used_ - 1];
        return out;
    }

    // The last ones in seconds, the oldest first, as many as there are and fit. Returns how many.
    std::size_t recent(std::span<float> to) const {
        const std::size_t many = std::min(to.size(), used_);
        for (std::size_t i = 0; i < many; ++i) {
            to[i] = static_cast<float>(kept_[(next_ + kFrames - many + i) % kFrames]);
        }
        return many;
    }

private:
    static constexpr std::size_t kFrames = 512;
    std::array<double, kFrames> kept_{};
    std::size_t next_ = 0, used_ = 0;
    Stopwatch watch_;
};

}  // namespace engine

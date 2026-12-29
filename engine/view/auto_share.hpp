// Chooses with how many pixels the scene is drawn, by the time frames take: fewer when the graphics card cannot keep up, more
// again when it can. It is slow on purpose, because a picture that keeps changing its sharpness is worse than a soft one.
#pragma once

#include <array>
#include <cstddef>

namespace engine {

inline constexpr std::array kShares{1.0, 0.77, 0.67, 0.59, 0.5};  // of the pixels each way, the steps that FSR 1 was made for

// The next one of these for a player who presses a key: 1, 0.77, ... 0.5, then 0, which stands for "automatic", and from the start.
constexpr double next_share(double share) {
    for (const double one : kShares) {
        if (share > 0 && one < share) {
            return one;
        }
    }
    return share <= 0 ? 1 : 0;
}

class AutoShare {
public:
    // `goal`: seconds a frame may take. A window waits for the screen's beat, so give the beat if that is longer.
    explicit AutoShare(double goal) : goal_(goal) {}

    // After each frame: how long it took, in seconds. Gives the share for the next one.
    double next(double frame);
    double share() const { return kShares[step_]; }
    void set_goal(double goal) { goal_ = goal; }

private:
    void go_to(std::size_t step);

    double goal_;
    std::size_t step_ = 0;
    double sum_ = 0;          // of the frames since the last look at them
    int frames_ = 0, slow_looks_ = 0;
    double since_change_ = 0;
    double patience_ = kShortest;   // how long all must have gone well before one step up is tried
    bool went_up_ = false;          // by the last change
    bool hitch_before_ = false;     // the last frame was a very long one
    double at_full_ = 0;            // how long a frame took before the first step down
    static constexpr double kShortest = 5, kLongest = 300;
};

}  // namespace engine

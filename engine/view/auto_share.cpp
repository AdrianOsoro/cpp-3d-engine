#include "engine/view/auto_share.hpp"

#include <algorithm>
#include <utility>

namespace engine {

namespace {

constexpr double kLook = 0.5;       // seconds between two looks at the mean time of a frame
constexpr double kHitch = 0.1;      // a single frame this long is a file or the desktop, but a second one after it is not
constexpr double kMayExceed = 1.1;  // times the goal: clocks and screens are never quite even
constexpr double kSettled = 30;     // seconds after which a step up counts as a success
constexpr double kHelped = 0.95;

}  // namespace

void AutoShare::go_to(std::size_t step) {
    went_up_ = step < step_;
    step_ = step;
    since_change_ = 0;
    slow_looks_ = 0;
}

// How much time is left over cannot be seen: with a screen to wait for, a frame takes one beat whether the card was busy for
// all of it or not. So a step up has to be tried, and each try that fails doubles the wait before the next.
double AutoShare::next(double frame) {
    if (const bool before = std::exchange(hitch_before_, frame > kHitch); hitch_before_ && !before) {
        return share();
    }
    since_change_ += frame;
    sum_ += frame;
    ++frames_;
    if (sum_ < kLook) {
        return share();
    }
    const double mean = sum_ / frames_;
    sum_ = 0;
    frames_ = 0;
    if (mean > goal_ * kMayExceed) {
        if (++slow_looks_ < 2) {
            return share();
        }
        if (went_up_ && since_change_ < kSettled) {
            patience_ = std::min(patience_ * 2, kLongest);
        }
        if (step_ == 0) {
            at_full_ = mean;
        }
        if (step_ + 1 < kShares.size()) {
            go_to(step_ + 1);
        } else if (at_full_ > 0 && mean > at_full_ * kHelped) {
            // Not even half the pixels made it quicker, so something else is slow, and a soft picture would be for nothing.
            patience_ = kLongest;
            go_to(0);
            slow_looks_ = -static_cast<int>(kLongest / kLook);
        }
        return share();
    }
    slow_looks_ = std::min(slow_looks_, 0);
    if (went_up_ && since_change_ >= kSettled) {
        went_up_ = false;
        patience_ = std::max(patience_ / 2, kShortest);
    }
    if (step_ > 0 && since_change_ >= patience_) {
        go_to(step_ - 1);
    }
    return share();
}

}  // namespace engine

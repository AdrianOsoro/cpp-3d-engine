// The automatic share of pixels, with made-up graphics cards: a frame takes `fixed` seconds and `pixels` more at full size.
#include <algorithm>
#include <cmath>
#include <print>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/view/auto_share.hpp"

using namespace engine;

namespace {

constexpr double kGoal = 1.0 / 60;

struct Run {
    double share = 1, slow = 0;  // at the end; seconds spent in frames over the goal
    int changes = 0;
};

Run play(AutoShare& choose, double seconds, double fixed, double pixels, bool waits_for_screen = true) {
    Run out{.share = choose.share()};
    for (double t = 0; t < seconds;) {
        double frame = fixed + pixels * out.share * out.share;
        out.slow += frame > kGoal * 1.1 ? frame : 0;
        if (waits_for_screen) {
            frame = std::max(frame, kGoal);
        }
        t += frame;
        const double next = choose.next(frame);
        out.changes += next != out.share ? 1 : 0;
        out.share = next;
    }
    return out;
}

void test_quick_card() {
    AutoShare choose(kGoal);
    const Run run = play(choose, 600, 0.001, 0.005);
    CHECK(run.share == 1 && run.changes == 0);
}

void test_slow_card() {
    AutoShare choose(kGoal);
    CHECK(play(choose, 5, 0.002, 0.030).share < 0.7);  // 32 ms at full size, 15.5 ms at 0.67
    // Tries to go up again, but ever more rarely: nearly all the time it neither changes nor is late.
    const Run hour = play(choose, 3600, 0.002, 0.030);
    std::println("a slow card: {} changes and {:.0f} s too slow in an hour", hour.changes, hour.slow);
    CHECK(hour.changes < 50 && hour.slow < 60);
}

void test_load_comes_and_goes() {
    for (const bool waits : {true, false}) {
        AutoShare choose(kGoal);
        play(choose, 60, 0.002, 0.005, waits);
        CHECK(play(choose, 10, 0.002, 0.045, waits).share <= 0.59);
        CHECK(play(choose, 120, 0.002, 0.005, waits).share == 1);
    }
}

void test_hitches() {
    AutoShare choose(kGoal);
    for (int i = 0; i < 2000; ++i) {
        CHECK(choose.next(i % 20 == 0 ? 0.3 : kGoal) == 1);
    }
}

// If the processor is what is slow, fewer pixels are of no use, and the picture must not stay soft for nothing.
void test_not_the_card() {
    AutoShare choose(kGoal);
    const Run run = play(choose, 200, 0.040, 0.0005);
    CHECK(run.share == 1 && run.changes <= 5);
}

}  // namespace

int main() {
    test_quick_card();
    test_slow_card();
    test_load_comes_and_goes();
    test_hitches();
    test_not_the_card();
}

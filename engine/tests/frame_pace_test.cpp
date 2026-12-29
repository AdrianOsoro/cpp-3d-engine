// The time of the main loop, by an invented clock, and once by the real one.
#include "engine/base/frame_pace.hpp"

#include <algorithm>
#include <cmath>
#include <print>
#include <vector>

#include "engine/base/timing.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/view/auto_share.hpp"

using namespace engine;

namespace {

bool near(double a, double b, double by = 1e-9) { return std::abs(a - b) <= by; }

void test_world_time() {
    FramePace pace;
    CHECK(pace.next(1000).passed == 0);  // it began long before the loop did
    FramePace::Frame frame = pace.next(1000.016);
    CHECK(near(frame.passed, 0.016) && near(frame.world, 0.016) && !frame.halted);
    // The whole program stood still for a moment, or for a year.
    for (const double halt : {1.1, 5.0, 3.2e7}) {
        const double before = 2000;
        FramePace one;
        one.next(before);
        frame = one.next(before + halt);
        CHECK(near(frame.passed, halt) && frame.world == FramePace::kLongestStep && frame.halted);
        frame = one.next(before + halt + 0.01);  // and after it everything is as usual
        CHECK(near(frame.passed, 0.01, 1e-7) && near(frame.world, 0.01, 1e-7) && !frame.halted);
    }
    frame = pace.next(900);  // a clock that runs back
    CHECK(frame.passed == 0 && frame.world == 0 && !frame.halted);
    CHECK(near(pace.next(900.01).world, 0.01));
}

// What play.cpp does with the length of a frame: the numbers on the screen and the automatic sharpness.
struct Watched {
    FramePace pace;
    FrameTimer timer;
    AutoShare chooser{1.0 / 55};
    double now = 100, lowest = 1;
    int halts = 0;

    Watched() { pace.next(now); }
    void frame(double seconds, bool excused = false) {
        const FramePace::Frame one = pace.next(now += seconds, excused);
        CHECK(one.world <= 0.1 + 1e-9);
        if (one.halted) {
            ++halts;
        } else {
            timer.add(one.passed);
            lowest = std::min(lowest, chooser.next(one.passed));
        }
    }
};

void test_slow_is_no_halt() {
    // A computer that manages 8 frames a second needs fewer pixels most of all.
    Watched slow;
    for (int i = 0; i < 20; ++i) {
        slow.frame(0.125);
    }
    CHECK(slow.chooser.share() < 1 && slow.halts == 0 && slow.timer.times().frames == 20 && near(slow.timer.times().average, 0.125));
    // One hitch is seen, but it is not the graphics card's fault.
    Watched hitch;
    for (int i = 0; i < 300; ++i) {
        hitch.frame(i == 150 ? 0.15 : 0.016);
    }
    CHECK(near(hitch.timer.times().worst, 0.15) && hitch.chooser.share() == 1 && hitch.halts == 0);
    // Several among a hundred are among the slow ones too.
    for (int i = 0; i < 300; ++i) {
        hitch.frame(i % 40 == 0 ? 0.15 : 0.016);
    }
    CHECK(near(hitch.timer.times().slow, 0.15) && hitch.chooser.share() == 1);
    // A halt of 3 s spoils neither.
    Watched halt;
    for (int i = 0; i < 300; ++i) {
        halt.frame(i == 150 ? 3 : 0.016);
    }
    CHECK(near(halt.timer.times().worst, 0.016) && halt.chooser.share() == 1 && halt.halts == 1);
    // But a row of such frames is a very slow computer, and not even that is hidden.
    Watched crawling;
    for (int i = 0; i < 20; ++i) {
        crawling.frame(1.5);
    }
    CHECK(crawling.halts == 1 && crawling.timer.times().frames == 19 && crawling.lowest < 1);
}

void test_excused() {
    Watched one;
    for (int i = 0; i < 300; ++i) {
        one.frame(i % 10 == 0 ? 0.3 : 0.016, i % 10 == 0);  // hidden again and again
    }
    CHECK(one.halts == 30 && near(one.timer.times().worst, 0.016) && one.chooser.share() == 1);

    SleepWatch watch;
    CHECK(!watch.slept(1000, 5000));  // it slept long before the game began
    CHECK(!watch.slept(1000.016, 5000.016) && !watch.slept(1003, 5003.001));  // a slow frame is no sleep
    CHECK(watch.slept(1003.02, 8600) && !watch.slept(1003.04, 8600.02));
    SleepWatch real;
    CHECK(!real.slept() && !real.slept());
}

// Plays a loop whose frames need `work(i)` seconds. Returns the times at which they began.
template <typename Work>
std::vector<double> begin_times(double limit, int frames, Work work) {
    FramePace pace;
    pace.limit_to(limit);
    std::vector<double> out;
    double now = 50;
    for (int i = 0; i < frames; ++i) {
        const double wait = pace.wait(now);
        CHECK(wait >= 0 && (limit <= 0 ? wait == 0 : wait <= 1 / limit + 1e-9));
        now += wait;
        out.push_back(now);
        now += work(i);
    }
    return out;
}

void test_limit() {
    for (const double limit : {30.0, 60.0, 144.0}) {
        // Quick frames of any length: exactly the wanted number, evenly.
        Dice dice;
        std::vector<double> times = begin_times(limit, 1000, [&](int) { return static_cast<double>(dice.next(900)) / 1000 / limit; });
        CHECK(near(times.back() - times.front(), 999 / limit, 1e-6));
        for (std::size_t i = 1; i < times.size(); ++i) {
            CHECK(near(times[i] - times[i - 1], 1 / limit, 1e-6));
        }
        // Now and then one takes a little too long: the average stays.
        times = begin_times(limit, 1001, [&](int i) { return (i % 10 == 5 ? 1.4 : 0.3) / limit; });
        CHECK(near(times.back() - times.front(), 1000 / limit, 1e-6));
        // The computer slept: no burst of frames afterwards.
        times = begin_times(limit, 100, [&](int i) { return i == 50 ? 3600 : 0.1 / limit; });
        CHECK(near(times[51] - times[50], 3600, 1e-6));
        for (std::size_t i = 52; i < times.size(); ++i) {
            CHECK(near(times[i] - times[i - 1], 1 / limit, 1e-6));
        }
        // Too slow for the limit: it does not wait at all.
        times = begin_times(limit, 100, [&](int) { return 1.5 / limit; });
        CHECK(near(times.back() - times.front(), 99 * 1.5 / limit, 1e-6));
    }
    begin_times(0, 100, [](int) { return 0.001; });
    // Changed while it runs.
    FramePace pace;
    pace.limit_to(10);
    pace.wait(1);
    pace.limit_to(100);
    CHECK(pace.wait(1.001) == 0 && near(pace.wait(1.002), 0.009));
    pace.limit_to(0);
    CHECK(pace.wait(1.003) == 0);
}

void test_real_clock() {
    const Stopwatch watch;
    FramePace pace;
    pace.limit_to(200);
    for (int i = 0; i <= 40; ++i) {
        sleep_exactly(pace.wait(watch.seconds()));
    }
    CHECK(watch.seconds() >= 0.2 - 1e-3);  // never too fast; how much slower is up to the computer
    const Stopwatch none;
    sleep_exactly(0);
    sleep_exactly(-1);
    CHECK(none.seconds() < 1);
}

}  // namespace

int main() {
    test_world_time();
    test_slow_is_no_halt();
    test_excused();
    test_limit();
    test_real_clock();
    std::println("the time of the main loop: all good");
}

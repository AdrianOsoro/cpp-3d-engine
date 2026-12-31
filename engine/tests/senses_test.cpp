// Who sees and hears whom: how fast, how far, round which corner, how they forget, that the looks are spread over the steps, and that any number of threads
// gives the same.
#include "engine/minds/senses.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;

namespace {

constexpr float kStep = 1.0F / 60;
const Senses::IsClear kOpen = [](const Place&, const Place&, std::uint32_t, std::uint32_t) { return true; };

// Seconds until the only watcher is sure of the only one to be seen; 99: never within ten.
float until_sure(Jobs& jobs, const Watcher& me, const Visible& one, const Senses::IsClear& is_clear = kOpen) {
    Senses senses;
    for (int i = 1; i <= 600; ++i) {
        senses.step({&me, 1}, {&one, 1}, {}, kStep, jobs, is_clear);
        if (!senses.of(0).empty() && senses.of(0).front().sure >= 1) {
            return static_cast<float>(i) * kStep;
        }
    }
    return 99;
}
Visible at(double x, double z) { return {.middle = {x, 0, z}}; }

void test_seeing(Jobs& jobs) {
    const Watcher me{.eyes = {0, 0, 0}};
    const float close = until_sure(jobs, me, at(0, -2)), middle = until_sure(jobs, me, at(0, -12)), far = until_sure(jobs, me, at(0, -24));
    std::printf("sure after %.2f s at 2 m, %.2f at 12 m, %.2f at 24 m\n", static_cast<double>(close), static_cast<double>(middle), static_cast<double>(far));
    CHECK(close < 0.35F && middle > 1.5F * close && far > 1.8F && far < 2.3F);
    CHECK(until_sure(jobs, me, at(0, -26)) == 99);                     // too far
    CHECK(until_sure(jobs, me, at(0, 5)) == 99);                       // behind
    CHECK(until_sure(jobs, me, at(0, 1)) < 0.4F);                      // behind, but so near that one feels it
    CHECK(until_sure(jobs, me, at(8, -9)) > 1.3F * until_sure(jobs, me, at(0, -12.04)));  // at the edge of the view it takes longer
    CHECK(until_sure(jobs, me, {.middle = {0, 0, -12}, .shows = 0.5F}) > 1.7F * middle);  // who crouches
    CHECK(until_sure(jobs, me, {.middle = {0, 0, -12}, .shows = 0}) == 99);
    CHECK(until_sure(jobs, me, at(0, -12), [](const Place&, const Place&, std::uint32_t, std::uint32_t) { return false; }) == 99);
    // Over a low wall only the head shows.
    const float head = until_sure(jobs, me, at(0, -12), [](const Place&, const Place& to, std::uint32_t, std::uint32_t) { return to.y > 0.5; });
    CHECK(head > 1.7F * middle && head < 2.3F * middle);
}

void test_forgetting(Jobs& jobs) {
    const Watcher me{.eyes = {0, 0, 0}};
    Senses senses;
    Visible one = at(0, -5);
    const auto pass = [&](float seconds) {
        for (int i = 0; i < std::lround(seconds / kStep); ++i) {
            senses.step({&me, 1}, {&one, 1}, {}, kStep, jobs, kOpen);
        }
    };
    pass(2);
    CHECK(senses.of(0).size() == 1 && senses.of(0)[0].sure == 1 && senses.of(0)[0].sees);
    one = at(0, 30);  // gone
    pass(5);
    CHECK(senses.of(0)[0].sure == 1 && !senses.of(0)[0].sees && senses.of(0)[0].at.z == -5);  // where it was, not where it is
    pass(3);
    CHECK(senses.of(0)[0].sure < 0.6F && senses.of(0)[0].sure > 0.4F);
    pass(2.5F);
    CHECK(senses.of(0).empty());
}

// A game may draw a picture, or put somebody new in the world, before the first step.
void test_before_the_first_step() {
    Senses senses;
    CHECK(senses.of(3).empty());
    senses.forget(3);
    CHECK(senses.of(3).empty());
}

void test_hearing(Jobs& jobs) {
    const auto hears = [&](const Watcher& me, double far, bool open) {
        Senses senses;
        const NoiseHeard noise{.at = {0, 0, far}, .carries = 10, .by = 7};
        senses.step({&me, 1}, {}, {&noise, 1}, kStep, jobs, [&](const Place&, const Place&, std::uint32_t, std::uint32_t) { return open; });
        return senses.of(0).empty() ? 0.0F : senses.of(0)[0].sure;
    };
    const Watcher me{.eyes = {0, 0, 0}};
    CHECK(hears(me, 9, true) > 0 && hears(me, 11, true) == 0);
    CHECK(hears(me, 9, false) == 0 && hears(me, 4, false) > 0);         // through a wall only half as far
    CHECK(hears(me, 1, true) > hears(me, 9, true) && hears(me, 0, true) <= 0.5F);  // nobody is ever sure by hearing alone
    CHECK(hears({.eyes = {}, .hears = 0}, 1, true) == 0 && hears({.eyes = {}, .hears = 2}, 19, true) > 0);
    CHECK(hears({.eyes = {}, .self = 7}, 1, true) == 0);                // one's own steps
}

// They stand all over a field with walls that are only a formula here.
void test_many(Jobs& alone, Jobs& together, std::size_t count) {
    Dice dice;
    const auto number = [&](double low, double high) { return low + (high - low) * dice.next(100'000) / 100'000; };
    const double wide = 3 * std::sqrt(static_cast<double>(count));
    std::vector<Watcher> watchers;
    std::vector<Visible> all;
    std::vector<NoiseHeard> noises;
    for (std::uint32_t i = 0; i < count; ++i) {
        const Place here{number(-wide, wide), 0, number(-wide, wide)};
        const auto turn = static_cast<float>(number(0, 6.28));
        all.push_back({.middle = here});
        watchers.push_back({.eyes = here, .ahead = {std::sin(turn), 0, std::cos(turn)}, .far = 20, .self = i});
    }
    for (std::uint32_t i = 0; i < 10; ++i) {
        noises.push_back({.at = all[i].middle, .by = i});
    }
    const Senses::IsClear walls = [](const Place& a, const Place& b, std::uint32_t, std::uint32_t) { return std::floor(a.x / 15) == std::floor(b.x / 15); };
    Senses one, many;
    std::size_t most = 0, least = SIZE_MAX;
    std::vector<double> times;
    for (int step = 0; step < 120; ++step) {
        for (Visible& v : all) {
            v.middle = v.middle + Vec3{0.02F, 0, 0.01F};
        }
        const auto begun = std::chrono::steady_clock::now();
        one.step(watchers, all, noises, kStep, alone, walls);
        times.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count());
        many.step(watchers, all, noises, kStep, together, walls);
        most = std::max(most, one.asked()), least = std::min(least, one.asked());
        CHECK(one.asked() == many.asked());
    }
    std::size_t known = 0;
    for (std::size_t i = 0; i < count; ++i) {
        CHECK(std::ranges::equal(one.of(i), many.of(i), [](const Noticed& a, const Noticed& b) { return a.who == b.who && a.sure == b.sure && a.at == b.at && a.sees == b.sees; }));
        CHECK(std::ranges::is_sorted(one.of(i), std::greater{}, &Noticed::sure));
        CHECK(std::ranges::none_of(one.of(i), [&](const Noticed& n) { return n.who == i; }));
        known += one.of(i).size();
    }
    std::ranges::sort(times);
    std::printf("%zu creatures: %.3f ms a step on one thread, longest %.3f; %zu to %zu rays a step, %zu noticed\n", count, times[60], times.back(), least, most, known);
    CHECK(known > count);
    if (count >= 1000) {
        CHECK(most < least + least / 4);  // no step has to do much more than another
    }
}

}  // namespace

int main() {
    Jobs alone(1), together(4);
    test_before_the_first_step();
    test_seeing(alone);
    test_forgetting(alone);
    test_hearing(alone);
    for (const std::size_t count : {40u, 1000u, 5000u}) {
        test_many(alone, together, count);
    }
}

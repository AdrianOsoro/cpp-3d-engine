// Where the sun's maps lie, what they see, and when each is drawn anew. The maps themselves: shadow_test.
#include <algorithm>
#include <array>
#include <cmath>

#include "engine/tests/check.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/sun_view.hpp"

using namespace engine;

namespace {

const SunAxes kAxes(kAfternoonSun);
constexpr Place kFar{204800.3, 40.7, -102400.9};

double from_whole(double value) { return std::abs(value - std::round(value)); }

void test_middles_keep_to_the_texels() {
    for (const ShadowQuality quality : {ShadowQuality::normal, ShadowQuality::fine}) {
        const SunRules rules = sun_rules(quality);
        for (std::size_t map = 0; map < rules.maps; ++map) {
            const Place first = sun_map_middle(kAxes, rules, map, kFar);
            for (int step = 0; step < 50; ++step) {
                const Place eye{kFar.x + step * 0.137, kFar.y + step * 0.011, kFar.z - step * 0.093};
                const Place middle = sun_map_middle(kAxes, rules, map, eye), moved = kAxes.seen(first, middle), off = kAxes.seen(middle, eye);
                CHECK(from_whole(moved.x / rules.texel(map)) < 1e-4 && from_whole(moved.y / rules.texel(map)) < 1e-4);
                CHECK(std::abs(off.x) <= rules.texel(map) * 0.501 && std::abs(off.y) <= rules.texel(map) * 0.501);
                CHECK(std::abs(off.z) <= rules.radius[map] / 16 * 0.501);
            }
        }
        CHECK(kGone + *std::ranges::max_element(kMayMove) + 3 * rules.texel(0) / rules.radius[0] < 1);  // the rim is never looked at
    }
    CHECK(sun_rules(ShadowQuality::off).maps == 0);
}

// All that lies on one ray of the sun comes to lie on one point of the map, whichever way the sun stands.
void test_axes() {
    for (const Vec3 way : {Vec3{-0.55F, 0.85F, 0.62F}, {-0.55F, 0.85F, -0.62F}, {0, 1, 0}, {0.9F, 0.3F, -0.2F}, {-0.1F, 0.4F, 0.8F}, {-0.9F, 0.1F, 0.001F}}) {
        const Vec3 sun = unit(way);
        const SunAxes axes(sun);
        const Place from{12.5, -3.25, 700.75};
        const auto towards = [&](double far) { return Place{from.x + static_cast<double>(sun.x) * far, from.y + static_cast<double>(sun.y) * far, from.z + static_cast<double>(sun.z) * far}; };
        const Place nearer = axes.seen(from, towards(50));
        CHECK(std::abs(nearer.x) < 1e-9 && std::abs(nearer.y) < 1e-9 && nearer.z < -50 / std::sqrt(3.0) + 1e-3);
        const Place there = axes.seen({}, from), back = axes.place(there);
        CHECK(std::hypot(back.x - from.x, back.y - from.y, back.z - from.z) < 1e-9);
        CHECK(axes.stretch() >= 1 && axes.stretch() < 1.42);
        CHECK(std::isfinite(axes.steep_right) && std::isfinite(axes.steep_up) && std::abs(axes.steep_right) >= 1 && std::abs(axes.steep_up) >= 1);
    }
}

void test_what_throws_shadows() {
    const SunRules rules = sun_rules(ShadowQuality::normal);
    const Place middle = sun_map_middle(kAxes, rules, 0, kFar);
    const auto at = [&](double right, double up, double away) {
        const Place way = kAxes.place({right, up, away});
        return Place{middle.x + way.x - 16, middle.y + way.y - 16, middle.z + way.z - 16};
    };
    CHECK(sun_map_sees(kAxes, rules, 0, middle, at(0, 0, 0), 32));
    CHECK(sun_map_sees(kAxes, rules, 0, middle, at(0, 0, -5000), 32));   // far away, but between here and the sun
    CHECK(!sun_map_sees(kAxes, rules, 0, middle, at(0, 0, 5000), 32));   // behind everything
    CHECK(!sun_map_sees(kAxes, rules, 0, middle, at(80, 0, 0), 32));     // beside it
    CHECK(sun_map_sees(kAxes, rules, 0, middle, at(24 + 15, 0, 0), 32)); // its rim reaches in
}

void test_turns() {
    const SunRules rules = sun_rules(ShadowQuality::normal);
    SunTurns turns;
    std::array<SunTurn, kMostSunMaps> out;
    const auto next = [&](Place eye) { return turns.next(kAxes, rules, eye, out); };
    CHECK(next(kFar) == rules.maps);  // all at once in the beginning
    for (int i = 0; i < 100; ++i) {
        CHECK(next(kFar) == 0);  // nothing to do for someone who stands still
    }
    // Running: at most one a frame, each reaches as far as it must, and none is forgotten.
    Place eye = kFar;
    std::array<int, kMostSunMaps> drawn{};
    int most = 0;
    for (int i = 0; i < 6000; ++i) {
        eye.x += 7.0 / 60;
        const auto count = static_cast<int>(next(eye));
        most = std::max(most, count);
        for (int k = 0; k < count; ++k) {
            ++drawn[out[static_cast<std::size_t>(k)].map];
            CHECK(out[static_cast<std::size_t>(k)].moved);
        }
        for (std::size_t map = 0; map < rules.maps; ++map) {
            const Place way = kAxes.seen(*turns.map(map).middle, eye);
            CHECK(std::max(std::abs(way.x), std::abs(way.y)) <= rules.radius[map] * kMayMove[map] * 1.0001);
        }
    }
    CHECK(most == 1);
    CHECK(drawn[0] > drawn[1] && drawn[1] > drawn[2] && drawn[2] > 0 && drawn[3] > 0 && drawn[0] < 700);
    // While the land loads its casters change in every frame: still one map a frame, and each gets its turn.
    drawn = {};
    for (int i = 0; i < 200; ++i) {
        turns.casters_changed();
        const std::size_t count = next(eye);
        CHECK(count <= 1);
        if (count == 1) {
            ++drawn[out[0].map];
        }
    }
    CHECK(std::ranges::all_of(drawn, [](int count) { return count >= 5; }));
    CHECK(next({eye.x + 1e5, eye.y, eye.z}) == rules.maps);  // somewhere else altogether
}

// The sun moves on. Until its turn comes a map keeps the sun that it was drawn with, for it is only right with that one.
void test_the_sun_moves() {
    const SunRules rules = sun_rules(ShadowQuality::normal);
    SunTurns turns;
    std::array<SunTurn, kMostSunMaps> out;
    turns.next(kAxes, rules, kFar, out);
    const SunAxes later(unit({-0.56F, 0.84F, -0.62F}));
    std::array<int, kMostSunMaps> drawn{};
    for (int frame = 1; frame <= 30; ++frame) {
        const std::size_t count = turns.next(later, rules, kFar, out);
        CHECK(count <= 1);
        for (std::size_t k = 0; k < count; ++k) {
            CHECK(out[k].moved && out[k].axes.to_sun == later.to_sun && drawn[out[k].map]++ == 0);
        }
        for (std::size_t map = 0; map < rules.maps; ++map) {
            const SunTurns::Map& now = turns.map(map);
            const SunAxes& own = drawn[map] > 0 ? later : kAxes;
            CHECK(now.axes.to_sun == own.to_sun && *now.middle == sun_map_middle(own, rules, map, kFar));
        }
    }
    CHECK(std::ranges::all_of(drawn, [](int count) { return count == 1; }));
}

// While a map is being made no other is begun, except one that is of no use any more.
void test_busy() {
    const SunRules rules = sun_rules(ShadowQuality::normal);
    SunTurns turns;
    std::array<SunTurn, kMostSunMaps> out;
    CHECK(turns.next(kAxes, rules, kFar, out, true) == rules.maps && out[0].at_once && out[3].at_once);
    turns.casters_changed();
    for (int i = 0; i < 30; ++i) {
        CHECK(turns.next(kAxes, rules, kFar, out, true) == 0);
    }
    CHECK(turns.next(kAxes, rules, kFar, out) == 1 && !out[0].at_once);
    const Place there{kFar.x + rules.radius[0] * kMayMove[0] * 1.5, kFar.y, kFar.z};
    CHECK(sun_map_left(kAxes, rules, 0, kFar, there) > 1 && sun_map_left(kAxes, rules, 1, kFar, there) < 1);
    CHECK(turns.next(kAxes, rules, there, out, true) == 1 && out[0].map == 0 && out[0].at_once && out[0].moved);
}

}  // namespace

int main() {
    test_middles_keep_to_the_texels();
    test_axes();
    test_what_throws_shadows();
    test_turns();
    test_the_sun_moves();
    test_busy();
}

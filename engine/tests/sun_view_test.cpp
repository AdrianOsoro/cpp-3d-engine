// Where the sun's maps lie, what they see, and when each is drawn anew. The maps themselves: shadow_test.
#include <algorithm>
#include <array>
#include <cmath>

#include "engine/tests/check.hpp"
#include "engine/view/sun_view.hpp"

using namespace engine;

namespace {

const SunAxes kAxes(kToSun);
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
                CHECK(std::hypot(off.x, off.y, off.z) < rules.radius[map] * kMayMove[map]);  // or it would be drawn again at once
            }
        }
        CHECK(kGone + *std::ranges::max_element(kMayMove) + 3 * rules.texel(0) / rules.radius[0] < 1);  // the rim is never looked at
    }
    CHECK(sun_rules(ShadowQuality::off).maps == 0);
}

void test_what_throws_shadows() {
    const SunRules rules = sun_rules(ShadowQuality::normal);
    const Place middle = sun_map_middle(kAxes, rules, 0, kFar);
    const auto at = [&](double right, double up, double away) {
        const auto along = [&](double a, double b, double c) { return a * right + b * up + c * away; };
        return Place{middle.x + along(kAxes.right.x, kAxes.up.x, kAxes.away.x) - 16, middle.y + along(kAxes.right.y, kAxes.up.y, kAxes.away.y) - 16, middle.z + along(kAxes.right.z, kAxes.up.z, kAxes.away.z) - 16};
    };
    CHECK(sun_map_sees(kAxes, rules, 0, middle, at(0, 0, 0), 32));
    CHECK(sun_map_sees(kAxes, rules, 0, middle, at(0, 0, -5000), 32));   // far away, but between here and the sun
    CHECK(!sun_map_sees(kAxes, rules, 0, middle, at(0, 0, 5000), 32));   // behind everything
    CHECK(!sun_map_sees(kAxes, rules, 0, middle, at(60, 0, 0), 32));     // beside it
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
            CHECK(std::hypot(way.x, way.y, way.z) <= rules.radius[map] * kMayMove[map]);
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

}  // namespace

int main() {
    test_middles_keep_to_the_texels();
    test_what_throws_shadows();
    test_turns();
}

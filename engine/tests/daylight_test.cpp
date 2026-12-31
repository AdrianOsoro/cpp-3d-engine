// The light of the day: that sun, sky, shade and haze agree with one another and with what everyone has seen outside.
#include <algorithm>
#include <cmath>
#include <print>

#include "engine/tests/check.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/tone.hpp"

using namespace engine;

namespace {

float brightness(Vec3 light) { return 0.2126F * light.x + 0.7152F * light.y + 0.0722F * light.z; }
bool whole(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && v.x >= 0 && v.y >= 0 && v.z >= 0; }
Vec3 sun_at(float degrees) { return {-std::cos(degrees * 0.0174533F), std::sin(degrees * 0.0174533F), 0}; }

void test_afternoon() {
    const Daylight& day = afternoon();
    CHECK(day.to_sun.y > 0 && day.to_sun.z < 0);  // north of the equator it would be the other way round
    CHECK(day.sun_light.x > day.sun_light.y && day.sun_light.y > day.sun_light.z);  // warm
    for (const std::size_t side : {0U, 1U, 2U, 4U, 5U}) {
        CHECK(day.sky_light[side].z > day.sky_light[side].x);  // shade is bluish
        CHECK(side / 2 == 1 || day.sky_light[side].z < 2 * day.sky_light[side].x);  // but a grey wall does not look painted blue
        CHECK(brightness(day.sky_light[side]) < 0.5F * brightness(day.sun_light));
    }
    // All light together is nearly white: colours of things stay what they are.
    const Vec3 all = day.sun_light * day.to_sun.y + day.sky_light[2];
    CHECK(std::max({all.x, all.y, all.z}) < 1.25F * std::min({all.x, all.y, all.z}));
    CHECK(brightness(sky_towards(day, {0, 0, 1})) > brightness(sky_towards(day, {0, 1, 0})));  // pale at the horizon, deep blue above
    CHECK(brightness(sky_towards(day, day.to_sun)) > 2 * brightness(sky_towards(day, unit({-day.to_sun.x, day.to_sun.y, -day.to_sun.z}))));
}

// White in the shade still reads as white: dimmer and slightly cool, whichever way it faces and wherever the sun stands. By the sum of
// what a floor sees (two thirds of the sky's light with its clouds, the rest thrown back by what stands around) blue is 1.67 times as
// strong as red; walls see more of what stands around, so less. The limit leaves a twentieth for other suns. On the screen it is 1.29 times.
void test_white_in_the_shade() {
    constexpr float kMostBlue = 1.75F;
    for (const Vec3 to_sun : {kAfternoonSun, sun_at(75), sun_at(40), sun_at(15)}) {
        const Daylight day = daylight_at(to_sun);
        for (std::size_t side = 0; side < 6; ++side) {
            CHECK(day.sky_light[side].z < kMostBlue * day.sky_light[side].x);
            CHECK(day.sky_light[side].x < kMostBlue * day.sky_light[side].z);  // nor does it look yellow
        }
        const Vec3 shade = to_screen(day.sky_light[2] * 0.8F, day.exposure);
        const Vec3 light = day.sky_light[2] * 0.8F, bluest = to_screen({light.x, light.y, light.x * kMostBlue}, day.exposure);  // what that limit looks like on a screen
        CHECK(shade.z > shade.x && shade.z / shade.x < bluest.z / bluest.x);
        const Vec3 sun = to_screen((day.sun_light * day.to_sun.y + day.sky_light[2]) * 0.8F, day.exposure);
        CHECK(brightness(shade) < 0.8F * brightness(sun));
    }
}

// The later in the evening the wider the lens, but never so wide that it gets brighter while the sun goes down; and from morning to afternoon nothing changes.
void test_exposure() {
    for (const float high : {90.0F, 75.0F, 60.0F, 46.0F}) {
        CHECK(daylight_at(sun_at(high)).exposure == Daylight{}.exposure);
    }
    float before = 0, shown_before = 1e9F;
    for (const float high : {40.0F, 30.0F, 20.0F, 12.0F, 8.0F, 5.0F, 3.0F, 1.0F, 0.0F, -2.0F, -5.0F}) {
        const Daylight day = daylight_at(sun_at(high));
        const float all = brightness(day.sun_light) + brightness(day.sky_light[2]), shown = all * day.exposure;
        CHECK(day.exposure >= before);
        CHECK(shown < shown_before);
        before = day.exposure, shown_before = shown;
    }
    const Daylight low = daylight_at(sun_at(8));
    CHECK(low.exposure > 1.7F * Daylight{}.exposure && low.exposure < 3 * Daylight{}.exposure);
}

// Light on open ground is the sum of the clear sky's light from everywhere: the same sum done in another way.
void test_sky_light_is_the_sky() {
    const Daylight& day = afternoon();
    constexpr int kEdge = 200;
    Vec3 up;
    for (int i = 0; i < kEdge; ++i) {
        for (int j = 0; j < kEdge; ++j) {
            const float x = (static_cast<float>(i) + 0.5F) * 2 / kEdge - 1, z = (static_cast<float>(j) + 0.5F) * 2 / kEdge - 1;
            if (x * x + z * z < 1) {  // seen from straight above, equal parts of a disc are equal parts of the light on the ground
                up = up + sky_towards(day, {x, std::sqrt(1 - x * x - z * z), z}) * (4 / (3.14159F * kEdge * kEdge));
            }
        }
    }
    CHECK(std::abs(brightness(up) - brightness(day.clear_sky_light)) < 0.03F * brightness(up));
}

// The blurred sky in a mirror against the exact sum: twenty thousand looks, as many each way as the tiny mirrors of such a surface throw there.
void test_soft_sky() {
    for (const Vec3 sun : {kAfternoonSun, unit({-0.8F, 0.12F, -0.4F}), unit({-0.8F, 0.02F, -0.4F})}) {
        const Daylight day = daylight_at(sun);
        const Vec3 land = day.sky_light[3];
        const auto part_of = [](Vec3 a, Vec3 b, float part) { return a * (1 - part) + b * part; };
        for (const float rough : {0.2F, 0.35F, 0.5F, 0.7F, 0.93F}) {
            const float a = rough * rough;
            float sum = 0, worst = 0;
            int count = 0;
            for (const float turn : {0.0F, 0.4F, 1.57F, 3.14F}) {
                for (const float rise : {-0.5F, -0.1F, 0.02F, 0.1F, 0.3F, 0.6F, 0.95F}) {
                    const float round = std::atan2(sun.z, sun.x) + turn, flat = std::sqrt(1 - rise * rise);
                    const Vec3 to{flat * std::cos(round), rise, flat * std::sin(round)}, right = unit(cross(to, {0, 1, 0})), up = cross(right, to);
                    Vec3 light;
                    float whole = 0;
                    constexpr int kLooks = 20000;
                    for (int i = 0; i < kLooks; ++i) {
                        const float part = (static_cast<float>(i) + 0.5F) / kLooks, angle = static_cast<float>(std::fmod(i * 0.6180339887, 1.0) * 6.283185307);
                        const float c = std::sqrt((1 - part) / (1 + (a * a - 1) * part)), s = std::sqrt(1 - c * c);
                        const Vec3 way = (right * (s * std::cos(angle)) + up * (s * std::sin(angle)) + to * c) * (2 * c) - to;
                        const float counts = dot(way, to);
                        if (counts > 0) {
                            const Vec3 seen = way.y > 0 ? part_of(sky_towards(day, way), part_of(land, cloudy_sky_towards(day, way), way.y), a) : land;
                            light = light + seen * counts;
                            whole += counts;
                        }
                    }
                    const float off = std::abs(brightness(soft_sky_towards(day, to, rough)) * whole / brightness(light) - 1);
                    sum += off;
                    worst = std::max(worst, off);
                    ++count;
                }
            }
            std::println("sun {:.2f} high, {:.2f} rough: the mirrored sky is {:.1f} % off on average, {:.0f} % at most", day.to_sun.y, rough, sum / static_cast<float>(count) * 100, worst * 100);
            CHECK(sum / static_cast<float>(count) < 0.04F && worst < 0.18F);
        }
        CHECK(soft_sky_towards(day, {0, 1, 0}, 1) == day.sky_light[2]);  // a dull thing gets what a face gets
    }
}

void test_any_hour() {
    float redder = 0, darker = 1e9F;
    for (const float degrees : {80.0F, 40.0F, 20.0F, 8.0F, 2.0F}) {
        const Daylight day = daylight_at(sun_at(degrees));
        CHECK(day.sun_light.x / day.sun_light.z > redder && brightness(day.sun_light) < darker);
        redder = day.sun_light.x / day.sun_light.z;
        darker = brightness(day.sun_light);
    }
    for (const float degrees : {90.0F, 0.0F, -3.0F, -20.0F, -90.0F}) {
        const Daylight day = daylight_at(sun_at(degrees));
        CHECK(whole(day.sun_light) && std::ranges::all_of(day.sky_light, whole));
        for (const Vec3 direction : {Vec3{0, 1, 0}, Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, -1, 0}}) {
            CHECK(whole(sky_towards(day, direction)));
        }
    }
    CHECK(brightness(daylight_at(sun_at(-20)).sky_light[2]) < 0.001F);  // night
}

void test_haze() {
    const Daylight& day = afternoon();
    const Vec3 brick{0.3F, 0.1F, 0.06F}, there = unit({0.7F, 0.05F, 0.7F});
    CHECK(brightness(through_haze(day, brick, there * 1.0F)) - brightness(brick) < 0.001F);
    float gap = 1e9F;
    for (const float metres : {10.0F, 1000.0F, 5000.0F, 20000.0F}) {
        const Vec3 off = through_haze(day, brick, there * metres) - sky_towards(day, there);
        CHECK(std::sqrt(dot(off, off)) < gap);
        gap = std::sqrt(dot(off, off));
    }
    const Vec3 off = through_haze(day, brick, there * 100000.0F) - sky_towards(day, there);
    CHECK(dot(off, off) < 1e-8F);
}

// What docs/RENDERING.md asks of AgX: a middle grey stays, grey stays grey and never gets darker with more light, a strong colour turns pale instead of
// staying a flat patch, and the way back finds the light again.
void test_tone() {
    constexpr float kMost = 4.7F;  // the curve ends 5 stops above the middle grey
    const auto screen = [](float light) { return 1.055F * std::pow(light, 1 / 2.4F) - 0.055F; };
    CHECK(std::abs(to_screen({0.075F, 0.075F, 0.075F}, 2).x - screen(0.18F)) < 0.002F);
    float before = to_screen({}, 1).x;
    CHECK(before < 0.001F);
    for (float light = 0.001F; light < kMost; light *= 1.05F) {
        const Vec3 shown = to_screen({light, light, light}, 1);
        CHECK(shown.x > before && shown.x < 1 && std::abs(shown.x - shown.y) < 1e-4F && std::abs(shown.x - shown.z) < 1e-4F);
        before = shown.x;
    }
    for (const Vec3 colour : {Vec3{1, 0.5F, 0.2F}, Vec3{0.1F, 0.4F, 1}, Vec3{1, 0.05F, 0.05F}, Vec3{0.3F, 0.1F, 0.06F}}) {
        float bright = 0, strong = 1;
        for (float light = 0.02F; light < kMost; light *= 1.05F) {
            const Vec3 shown = to_screen(colour * light, 1);
            const float most = std::max({shown.x, shown.y, shown.z}), left = (most - std::min({shown.x, shown.y, shown.z})) / most;
            CHECK(brightness(shown) > bright && most <= 1);
            CHECK(light < 1 || left < strong);
            bright = brightness(shown), strong = left;
            if (most < 0.97F && std::min({shown.x, shown.y, shown.z}) > 0.01F) {
                const Vec3 off = to_light(shown, 1) - colour * light;
                CHECK(std::sqrt(dot(off, off)) < 0.01F * light);
            }
        }
    }
}

}  // namespace

int main() {
    test_afternoon();
    test_white_in_the_shade();
    test_exposure();
    test_sky_light_is_the_sky();
    test_soft_sky();
    test_any_hour();
    test_haze();
    test_tone();
    std::println("the light of the day: all as it should be");
}

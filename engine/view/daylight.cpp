#include "engine/view/daylight.hpp"

#include <algorithm>
#include <numbers>

namespace engine {

namespace {

float smooth(float from, float to, float value) {
    const float t = std::clamp((value - from) / (to - from), 0.0F, 1.0F);
    return t * t * (3 - 2 * t);
}

Vec3 mix(Vec3 a, Vec3 b, float part) { return a * (1 - part) + b * part; }

}  // namespace

Daylight daylight_at(double hour, double latitude, double season) {
    constexpr double kDegree = std::numbers::pi / 180;
    const double turn = (hour - 12) * 15 * kDegree, phi = latitude * kDegree, delta = season * kDegree;
    const double up = std::sin(phi) * std::sin(delta) + std::cos(phi) * std::cos(delta) * std::cos(turn);
    const double east = -std::cos(delta) * std::sin(turn), north = std::cos(phi) * std::sin(delta) - std::sin(phi) * std::cos(delta) * std::cos(turn);

    Daylight light;  // what the struct says is a clear day
    const Daylight day;
    light.to_sun = unit({static_cast<float>(east), static_cast<float>(up), static_cast<float>(-north)});
    const float height = light.to_sun.y;
    // The sun goes red as it sinks and is gone a little before it touches the horizon, where shadows would be endless.
    light.sun = mix(Vec3{1.9F, 0.75F, 0.25F}, day.sun, smooth(0.03F, 0.45F, height)) * smooth(0.015F, 0.12F, height);
    const float bright = smooth(-0.22F, 0.30F, height), red = smooth(-0.20F, 0.0F, height) * (1 - smooth(0.05F, 0.40F, height));
    const Vec3 night_low{0.020F, 0.028F, 0.055F}, night_high{0.004F, 0.007F, 0.020F}, night_light{0.018F, 0.026F, 0.052F};
    light.sky_low = mix(mix(night_low, day.sky_low, bright), Vec3{0.95F, 0.46F, 0.22F}, 0.6F * red);
    light.sky_high = mix(night_high, day.sky_high, bright);
    light.sky_light = mix(night_light, day.sky_light, bright);
    light.least = mix(Vec3{0.006F, 0.006F, 0.008F}, Vec3{0.05F, 0.047F, 0.045F}, bright);
    return light;
}

}  // namespace engine

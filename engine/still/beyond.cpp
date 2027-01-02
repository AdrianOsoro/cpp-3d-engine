#include "engine/still/beyond.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "engine/still/colours.hpp"

namespace engine::still {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kSunRadius = 0.004654F;  // radians: half of 0.5333 degrees
constexpr float kSunRim = kSunRadius * kSunRadius / 2;  // 1 - the cosine at its edge. So small that the usual sum would have no digits left

}  // namespace

Beyond::Beyond(const Daylight& day, std::optional<Vec3> even)
    : day_(day), without_sun_(day), even_(even), has_sun_(!even && !is_dark(day.sun_light) && day.to_sun.y > -kSunRadius), air_metres_(even || !std::isfinite(day.haze_metres) ? 0 : day.haze_metres) {
    without_sun_.sun_light = {};
    // On a face that looks at it, it makes what Daylight says; and that is the light of a white face, which is the light that arrives divided by pi.
    disc_ = day.sun_light * (kPi * sun_chance());
    right_ = unit(cross(std::abs(day.to_sun.y) < 0.9F ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, day.to_sun));
    up_ = cross(day.to_sun, right_);
}

float Beyond::sun_chance() { return 1 / (2 * kPi * kSunRim); }

bool Beyond::on_sun(Vec3 way) const {
    const Vec3 off = way - day_.to_sun;  // near the sun a cosine changes too little
    return has_sun_ && dot(off, off) < 2 * kSunRim;
}
Vec3 Beyond::to_sun(float a, float b) const {
    const float less = kSunRim * a, flat = std::sqrt(less * (2 - less)), round = 2 * kPi * b;
    return unit(day_.to_sun * (1 - less) + right_ * (flat * std::cos(round)) + up_ * (flat * std::sin(round)));
}

Vec3 Beyond::seen(Vec3 way) const { return even_ ? *even_ : sky_towards(day_, way); }

Vec3 Beyond::arrives(Vec3 way, Vec3 wide) const {
    if (even_) {
        return *even_;
    }
    const Vec3 around = day_.sky_light[3];
    if (way.y <= 0) {
        return around;
    }
    const Vec3 houses = mixed(around, cloudy_sky_towards(day_, way), way.y);
    return times(sky_towards(day_, way), kWhole - wide) + times(houses, wide);
}

Beyond::Air Beyond::air(Vec3 way) const {
    const Vec3 all = sky_towards(day_, way), of_sky = sky_towards(without_sun_, way);
    return {of_sky, all - of_sky};
}

}  // namespace engine::still

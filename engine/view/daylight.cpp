#include "engine/view/daylight.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace engine {

namespace {

// The air of the earth, in kilometres. Numbers from S. Hillaire, "A Scalable and Production Ready Sky and Atmosphere Rendering
// Technique" (2020), whose way of treating light that is scattered more than once is used here as well.
constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kGround = 6360, kTop = 6460, kEye = 0.05F;
constexpr Vec3 kAirScatters{5.802e-3F, 13.558e-3F, 33.1e-3F};  // blue most of all, which is why the sky is blue
constexpr float kDustScatters = 20e-3F, kDustTakes = 22e-3F;       // five times as much as over the open sea: air of a large town on a clear day
constexpr Vec3 kOzoneTakes{0.650e-3F, 1.881e-3F, 0.085e-3F};
constexpr float kAirHeight = 8, kDustHeight = 1.2F;  // over which each gets thinner by a factor of e
constexpr float kLandReflects = 0.25F;
// What concrete, brick, earth, grass and leaves around us throw back, taken together: as much, and warmer than white.
constexpr Vec3 kThrownBack{0.28F, 0.25F, 0.21F};
// The clouds that clouds.frag draws on a fine day, seen as a whole. sky_test measures them: they hide so much of the clear sky, and
// send so much of the sun's light down themselves.
constexpr float kCloudsHide = 0.04F, kCloudsSend = 0.048F;

// An eye opens wider for shade than for a wall in the sun, a picture cannot. So the sky counts for more than it has: with exactly its
// own light, shaded streets and the sky itself come out as dark as in a badly exposed photograph.
constexpr float kSkyCounts = 1.7F;

// The camera's white: as in a photograph, all the light of a fine day together counts as white, with a touch of warmth left.
constexpr Vec3 kWhite{1.16F, 1.22F, 1.29F};

Vec3 times(Vec3 a, Vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
Vec3 fading(Vec3 depth) { return {std::exp(-depth.x), std::exp(-depth.y), std::exp(-depth.z)}; }

struct Air {
    Vec3 scatters, takes;
    float dust;
};
Air air_at(float height) {
    const float air = std::exp(-height / kAirHeight), dust = std::exp(-height / kDustHeight), ozone = std::max(0.0F, 1 - std::abs(height - 25) / 15);
    const Vec3 scatters = kAirScatters * air;
    const float taken = kDustTakes * dust;
    return {scatters, scatters + kOzoneTakes * ozone + Vec3{taken, taken, taken}, kDustScatters * dust};
}

// A point `t` along a way that begins at `radius` and rises with the cosine `rise`: how far it is from the earth's middle.
float radius_after(float radius, float rise, float t) { return std::sqrt(radius * radius + t * t + 2 * radius * t * rise); }
float way_to(float sphere, float radius, float rise) { return -radius * rise + std::sqrt(std::max(0.0F, radius * radius * (rise * rise - 1) + sphere * sphere)); }
bool meets_ground(float radius, float rise) { return rise < 0 && radius * radius * (1 - rise * rise) < kGround * kGround; }

Vec3 arrives_from_space(float radius, float rise) {
    if (meets_ground(radius, rise)) {
        return {};
    }
    constexpr int kSteps = 10;
    const float way = way_to(kTop, radius, rise);
    Vec3 depth;
    for (int i = 0; i < kSteps; ++i) {  // short steps where the air is thick
        const float from = static_cast<float>(i) / kSteps, to = static_cast<float>(i + 1) / kSteps, middle = (from + to) / 2;
        depth = depth + air_at(radius_after(radius, rise, middle * middle * way) - kGround).takes * ((to * to - from * from) * way);
    }
    return fading(depth);
}

struct Seen {
    Vec3 once;                // sun, air, eye, without the angle's part
    Vec3 dust;                // the same with dust
    Vec3 often;               // light that was scattered before
    Vec3 passed{1, 1, 1};     // what is left of light from the far end
    Vec3 share;               // of light that would come evenly from everywhere, how much is sent on
};

// What one sees along a way through the air. `sun_rise` is the sine of the sun's height, `towards` the cosine of the angle to it.
template <typename Often>
Seen look(float radius, float rise, float sun_rise, float towards, int steps, Often often) {
    Seen seen;
    const float way = meets_ground(radius, rise) ? -radius * rise - std::sqrt(std::max(0.0F, radius * radius * (rise * rise - 1) + kGround * kGround)) : way_to(kTop, radius, rise);
    for (int i = 0; i < steps; ++i) {
        const float from = static_cast<float>(i) / static_cast<float>(steps), to = static_cast<float>(i + 1) / static_cast<float>(steps), middle = (from + to) / 2;
        const float t = middle * middle * way, here = radius_after(radius, rise, t), length = (to * to - from * from) * way;
        const Air air = air_at(here - kGround);
        const Vec3 fades = fading(air.takes * length);
        const auto over = [&](float passed, float faded, float takes) { return passed * (1 - faded) / takes; };  // the mean over the step, times its length
        const Vec3 weight{over(seen.passed.x, fades.x, air.takes.x), over(seen.passed.y, fades.y, air.takes.y), over(seen.passed.z, fades.z, air.takes.z)};
        const Vec3 sun = times(weight, arrives_from_space(here, (radius * sun_rise + t * towards) / here));
        const Vec3 all = air.scatters + Vec3{air.dust, air.dust, air.dust};
        seen.once = seen.once + times(sun, air.scatters);
        seen.dust = seen.dust + sun * air.dust;
        seen.often = seen.often + times(times(weight, all), often(here - kGround));
        seen.share = seen.share + times(weight, all);
        seen.passed = times(seen.passed, fades);
    }
    return seen;
}

// How bright the air is all round at some heights, from light that has been scattered at least twice.
class Often {
public:
    explicit Often(float sun_rise) {
        constexpr int kRound = 8, kHigh = 8;
        for (std::size_t i = 0; i < kHeights; ++i) {
            const float radius = kGround + kEye + height(i);
            Vec3 second, again;
            for (int h = 0; h < kHigh; ++h) {
                const float rise = (static_cast<float>(h) + 0.5F) * 2 / kHigh - 1;  // even steps of the sine are even parts of the sphere
                for (int r = 0; r < kRound; ++r) {
                    const float angle = (static_cast<float>(r) + 0.5F) * kPi / kRound;
                    const float towards = rise * sun_rise + std::sqrt((1 - rise * rise) * (1 - sun_rise * sun_rise)) * std::cos(angle);
                    const Seen seen = look(radius, rise, sun_rise, towards, 12, [](float) { return Vec3{}; });
                    second = second + (seen.once + seen.dust) * (1 / (4 * kPi));
                    if (meets_ground(radius, rise)) {
                        second = second + times(seen.passed, arrives_from_space(kGround, sun_rise)) * (kLandReflects / kPi * std::max(0.0F, sun_rise));
                    }
                    again = again + seen.share;
                }
            }
            constexpr float kPart = 1.0F / (kRound * kHigh);
            // A third time, a fourth, and so on without end: 1 + a + a * a + ... = 1 / (1 - a)
            levels_[i] = {second.x * kPart / (1 - again.x * kPart), second.y * kPart / (1 - again.y * kPart), second.z * kPart / (1 - again.z * kPart)};
        }
    }
    Vec3 operator()(float up) const {
        const float at = std::sqrt(std::clamp((up - kEye) / kHighest, 0.0F, 1.0F)) * (kHeights - 1);
        const auto low = std::min(static_cast<std::size_t>(at), kHeights - 2);
        const float part = at - static_cast<float>(low);
        return levels_[low] * (1 - part) + levels_[low + 1] * part;
    }

private:
    static constexpr std::size_t kHeights = 12;
    static constexpr float kHighest = 60;
    static float height(std::size_t i) {
        const float part = static_cast<float>(i) / (kHeights - 1);
        return part * part * kHighest;
    }
    std::array<Vec3, kHeights> levels_;
};

// How much of the light goes on at an angle whose cosine is `c`, for a whole sphere of 1. Dust sends most of it nearly straight on.
float air_turns(float c) { return 3 / (16 * kPi) * (1 + c * c); }
// Small grains and a few large ones, which give the bright ring close to the sun.
float grains_turn(float on, float c) {
    const float x = 1 + on * on - 2 * on * c;
    return (1 - on * on) / (4 * kPi * x * std::sqrt(x));
}
float dust_turns(float c) { return 0.88F * grains_turn(0.7F, c) + 0.12F * grains_turn(0.95F, c); }

}  // namespace

Daylight daylight_at(Vec3 to_sun) {
    Daylight day;
    day.to_sun = unit(to_sun);
    const float radius = kGround + kEye, sun_rise = day.to_sun.y, sun_flat = std::sqrt(std::max(0.0F, 1 - sun_rise * sun_rise));
    day.sun_light = times(arrives_from_space(radius, sun_rise), kWhite);
    const Often often(sun_rise);
    day.sky.reserve(Daylight::kAcross * Daylight::kUp);
    for (std::size_t up = 0; up < Daylight::kUp; ++up) {
        const float root = static_cast<float>(up) / (Daylight::kUp - 1), rise = root * root;
        for (std::size_t across = 0; across < Daylight::kAcross; ++across) {
            const float round = 2 * static_cast<float>(across) / (Daylight::kAcross - 1) - 1;
            const float towards = rise * sun_rise + std::sqrt(1 - rise * rise) * sun_flat * round;
            const Seen seen = look(radius, rise, sun_rise, towards, 20, often);
            const Vec3 light = times(seen.once * air_turns(towards) + seen.often, kWhite) * (kPi * kSkyCounts);
            day.sky.push_back({light.x, light.y, light.z, seen.dust.y * kPi * kSkyCounts});
        }
    }
    // Light on a face: from each part of the sky as much as the face is turned towards it. Below the horizon lies the land.
    const float whole = std::max(0.0F, sun_rise);
    constexpr int kRound = 32, kHigh = 32;
    const auto gather = [&](int from, int to, auto light_from) {
        std::array<Vec3, 6> sum{};
        for (int h = from; h < to; ++h) {
            const float rise = (static_cast<float>(h) + 0.5F) / kHigh;
            const float flat = std::sqrt(1 - rise * rise);
            for (int r = 0; r < kRound; ++r) {
                const float angle = (static_cast<float>(r) + 0.5F) * 2 * kPi / kRound;
                const Vec3 direction{flat * std::cos(angle), rise, flat * std::sin(angle)};
                const Vec3 light = light_from(direction) * (2.0F / (kRound * kHigh));  // a half sphere, divided by pi as light on paper is
                const std::array<float, 6> turned{direction.x, -direction.x, direction.y, -direction.y, direction.z, -direction.z};
                for (std::size_t side = 0; side < 6; ++side) {
                    sum[side] = sum[side] + light * std::max(0.0F, turned[side]);
                }
            }
        }
        return sum;
    };
    day.clear_sky_light = gather(0, kHigh, [&](Vec3 direction) { return sky_towards(day, direction); })[2];
    const std::array<Vec3, 6> below = gather(-kHigh, 0, [&](Vec3) { return (day.sun_light * whole + day.clear_sky_light) * kLandReflects; });
    day.clouds_see = day.clear_sky_light + below[3];
    // Nobody sees the whole sky. The lower one looks, the more houses, trees and hills stand before it: all of it is hidden at the
    // horizon, nothing straight above, and evenly between. The sun shines on them, so their light is warmer than the sky's. This holds
    // for every face, whichever way it looks. Without it a white floor in the shade looks painted blue.
    const Vec3 around = times(day.sun_light * whole + day.clear_sky_light, kThrownBack);
    const std::array<Vec3, 6> above = gather(0, kHigh, [&](Vec3 direction) { return cloudy_sky_towards(day, direction) * direction.y + around * (1 - direction.y); });
    const std::array<Vec3, 6> under = gather(-kHigh, 0, [&](Vec3) { return around; });
    for (std::size_t side = 0; side < 6; ++side) {
        day.sky_light[side] = above[side] + under[side];
    }
    return day;
}

const Daylight& afternoon() {
    static const Daylight day = daylight_at(kAfternoonSun);
    return day;
}

Vec3 sky_towards(const Daylight& day, Vec3 direction) {
    const float rise = std::clamp(direction.y, 0.0F, 1.0F);
    const float flat = std::sqrt((direction.x * direction.x + direction.z * direction.z) * (day.to_sun.x * day.to_sun.x + day.to_sun.z * day.to_sun.z));
    const float round = (direction.x * day.to_sun.x + direction.z * day.to_sun.z) / std::max(flat, 1e-6F);
    const float x = std::clamp(round * 0.5F + 0.5F, 0.0F, 1.0F) * (Daylight::kAcross - 1), y = std::sqrt(rise) * (Daylight::kUp - 1);
    const auto left = std::min(static_cast<std::size_t>(x), Daylight::kAcross - 2), low = std::min(static_cast<std::size_t>(y), Daylight::kUp - 2);
    const float right = x - static_cast<float>(left), above = y - static_cast<float>(low);
    const auto mixed = [&](std::size_t channel) {
        const auto at = [&](std::size_t i, std::size_t j) { return day.sky[(low + j) * Daylight::kAcross + left + i][channel]; };
        return (at(0, 0) * (1 - right) + at(1, 0) * right) * (1 - above) + (at(0, 1) * (1 - right) + at(1, 1) * right) * above;
    };
    return Vec3{mixed(0), mixed(1), mixed(2)} + day.sun_light * (mixed(3) * dust_turns(dot(direction, day.to_sun)));
}

Vec3 cloudy_sky_towards(const Daylight& day, Vec3 direction) { return sky_towards(day, direction) * (1 - kCloudsHide) + day.sun_light * kCloudsSend; }

Vec3 through_haze(const Daylight& day, Vec3 colour, Vec3 from_eye) {
    const float far = std::sqrt(dot(from_eye, from_eye)), clear = std::exp(-far / day.haze_metres);
    return colour * clear + sky_towards(day, from_eye * (1 / far)) * (1 - clear);
}

// The upper part of "PBR Neutral" of the Khronos Group: whatever is not very bright keeps the colour it has, so brick stays brick.
// Only the brightest part is pressed together below 1, and turns whiter the brighter it is.
Vec3 to_screen(Vec3 light, float exposure) {
    constexpr float kFrom = 0.76F, kPale = 0.15F;
    light = light * exposure;
    const float peak = std::max({light.x, light.y, light.z});
    if (peak >= kFrom) {
        constexpr float kRest = 1 - kFrom;
        const float pressed = 1 - kRest * kRest / (peak + kRest - kFrom);
        const float pale = 1 - 1 / (kPale * (peak - pressed) + 1);
        light = light * (pressed / peak) * (1 - pale) + Vec3{pressed, pressed, pressed} * pale;
    }
    const auto screen = [](float l) { return std::pow(std::clamp(l, 0.0F, 1.0F), 1 / 2.2F); };
    return {screen(light.x), screen(light.y), screen(light.z)};
}

}  // namespace engine

// The light of one moment of the day: where the sun stands, how bright and which colour it is, and the sky, all worked out from the
// same air. This is the one place that says so: the light on the land, the sky, the haze and the shadows read it from here.
//
// Why reckoned, and not colours chosen by hand: a low sun then turns orange, shade turns blue and far towers take the colour of the
// sky behind them, all by themselves and always in agreement. It takes some milliseconds, once for each new place of the sun.
//
// Light is measured so that 1 is about what white paper in the sun sends to the eye.
#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "engine/base/maths.hpp"

namespace engine {

// An afternoon in autumn: the sun stands in the north-west, 46 degrees high. In Melbourne it never stands in the south.
inline const Vec3 kAfternoonSun = unit({-0.55F, 0.85F, -0.62F});

struct Daylight {
    static constexpr std::size_t kAcross = 32, kUp = 64;  // see sky.glsl for what lies where in the table

    Vec3 to_sun;
    Vec3 sun_light;                  // on a face that looks straight at the sun
    std::array<Vec3, 6> sky_light;   // on a face to each Side in the shade: from the sky with its clouds, and from land and houses around
    Vec3 clear_sky_light;            // on open ground from the clear sky alone, without clouds and houses
    Vec3 clouds_see;                 // what lights the clouds besides the sun: that sky above them and the land below
    float haze_metres = 9000;        // after so many metres of air, about two thirds of what one sees is haze
    float glowing = 0.5F;            // light of a lamp whose material is 1: by day not much against the sun
    float exposure = 1.8F;             // how much of the light the eye lets in, see tone.glsl
    // The sky's light from every direction above the horizon. The fourth number is what the dust near the ground adds, which
    // makes the glow round the sun: it depends so much on the angle that the angle's part is worked out for each pixel.
    std::vector<std::array<float, 4>> sky;
    // What a surface mirrors of all this if it is not quite smooth: the same sky with land under it, blurred once for each of these roughnesses,
    // 1/7, 2/7, ... 6/7. See soften().
    static constexpr std::size_t kSoft = 6, kSoftAcross = 16, kSoftUp = 24;
    std::vector<Vec3> soft;
};

Daylight daylight_at(Vec3 to_sun);
// Works out `soft` from all else. daylight_at() has done it; the painters do it again for a day that was changed by hand.
void soften(Daylight& day);
const Daylight& afternoon();  // daylight_at(kAfternoonSun), worked out once

// The same sums as in shaders/sky.glsl and shaders/tone.glsl, for painting without a graphics card. card_test compares the two.
Vec3 sky_towards(const Daylight& day, Vec3 direction);
Vec3 sky_light_on(const Daylight& day, Vec3 normal);  // on a dull face that looks there, from all of it
Vec3 soft_sky_towards(const Daylight& day, Vec3 direction, float rough);  // what is mirrored from there; also from below the horizon
Vec3 cloudy_sky_towards(const Daylight& day, Vec3 direction);  // with the light of its clouds spread evenly over it
Vec3 through_haze(const Daylight& day, Vec3 colour, Vec3 from_eye);
Vec3 to_screen(Vec3 light, float exposure);  // each 0..1

}  // namespace engine

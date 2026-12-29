// The light of a moment: where the sun stands and which colours sun, sky, lamps and haze have. Every painter gets the same
// numbers and mixes them the same way, so that a picture from a graphics card can be compared with the software painter's.
#pragma once

#include <cmath>

#include "engine/base/maths.hpp"

namespace engine {

// Colours are linear light: red, green, blue. A struct of plain floats, so that it can go to a graphics card as it is.
//   colour of a point = material * (sun * max(0, normal . to_sun) * shadow * min(1, sky / 4)
//                                   + (sky_light * (0.62 + 0.38 * normal.y) * fades(sky) + lamp_light * fades(lamp)) * (1 - 0.17 * shade)
//                                   + least)
// where sky and lamp (0 to 15) and shade (0 to 3) are mixed from the rectangle's four corners. Sunlight needs a little light
// of the sky in the cell: so it can never leak into a room through the inaccuracies of a shadow map.
struct Daylight {
    Vec3 to_sun{-0.463F, 0.716F, 0.522F};  // of length 1
    Vec3 sun{2.1F, 1.9F, 1.55F};           // black at night
    Vec3 sky_light{0.52F, 0.62F, 0.80F};   // what the whole open sky gives to a surface that looks up
    Vec3 lamp_light{1.25F, 0.86F, 0.48F};
    Vec3 least{0.10F, 0.09F, 0.08F};       // in the darkest corner, so that it is not quite black
    Vec3 sky_low{0.72F, 0.82F, 0.93F}, sky_high{0.24F, 0.45F, 0.82F};  // what one sees at the horizon, and overhead
    float haze_distance = 6000, haze_most = 0.75F;
    float shoulder = 0.35F, gain = 1.12F;  // on the screen: light / (1 + light * shoulder) * gain, then the power 1 / 2.2
};

// How much of the light is left at a level from 0 to 15.
inline float fades(float level) { return std::pow(0.8F, 15 - level); }

// `hour` from 0 to 24 by the sun: at 12 it is highest. `latitude` in degrees, negative in the south; `season` is how far north
// the sun stands, in degrees: 23.4 in June, 0 in March and September, -23.4 in December.
Daylight daylight_at(double hour, double latitude, double season = 0);

}  // namespace engine

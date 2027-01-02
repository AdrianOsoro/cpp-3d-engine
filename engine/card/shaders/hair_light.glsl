#ifndef HAIR_LIGHT
#define HAIR_LIGHT
// How hair throws light back. view/hair_light.cpp does the same sums and view/hair_light.hpp says why; hair_light_test reads this file as C++ and holds the
// two against each other, so it keeps to what both languages know. All directions have the length 1; `along` points to the tip of the hair.
const float kHairBends = 1.55, kHairStraight = (kHairBends - 1.0) * (kHairBends - 1.0) / ((kHairBends + 1.0) * (kHairBends + 1.0)), kHairShortest = 0.02;
const float kHairLeansMirrored = -2.0, kHairLeansThrough = 2.0 * (kHairBends - 1.0), kHairLeansReturned = 4.0 * kHairBends - 2.0;
const float kHairTurn = 6.2831853;

struct HairLight {  // the part of the sun's light that goes on to the eye, as back_from_sun() in surface.glsl
    vec3 mirrored, through, returned;
};

float hair_mirrors(float cosine) {
    const float x = 1.0 - clamp(cosine, 0.0, 1.0), x2 = x * x;
    return kHairStraight + (1.0 - kHairStraight) * x2 * x2 * x;
}
// Fitted by `hair_light_test fit`: how much light is mirrored, how much goes through, and how far round the hair the rest spreads.
float hair_mirrored_all(float x) { return 0.9917 + x * (-3.6230 + x * (5.7553 + x * (-4.3082 + x * (1.2555)))); }
float hair_through_all(float x) { return -0.1549 + x * (2.6276 + x * (-1.3242 + x * (-1.3999 + x * (1.1290)))); }
float hair_wide(float x) { return 0.7455 + x * (-0.2791 + x * (-2.6874 + x * (2.8051 + x * (-0.5274)))); }

float hair_fades(float slope, float leans, float wide) {
    const float flat_ = slope * wide, flat2 = flat_ * flat_;
    return 1.0 / ((1.0 + max(slope * leans, 0.0)) * (1.0 + 0.3 * flat2 * flat2));
}
float hair_along(float sum, float leans, float wide, float slope_eye, float slope_light) {
    const float off = (sum - 2.0 * sin(leans * 0.5)) / wide;
    return exp(-0.5 * off * off) / (wide * sqrt(kHairTurn)) * hair_fades(slope_eye, leans, wide) * hair_fades(slope_light, leans, wide);
}
float hair_lost_by(float much, float leans, float slope, float tilt) {
    const float back = max(-slope * leans, 0.0);
    return 2.0 * much * back / (1.0 + tilt * back);
}
float hair_lost(float slope, float cosine, float tilt) {
    return (hair_lost_by(0.07, kHairLeansMirrored, slope, tilt) + hair_lost_by(0.87, kHairLeansThrough, slope, tilt) + hair_lost_by(0.06, kHairLeansReturned, slope, tilt)) * min(cosine / 0.25, 1.0);
}

// `colour`: what is left of light that has gone twice through the middle of a hair. `rough`: radians by which the white gleam is spread. `tilt`: radians by
// which the scales lean.
HairLight hair_light(vec3 colour, float rough, float tilt, vec3 along, vec3 to_eye, vec3 to_light) {
    const float even = clamp(rough, 0.03, 0.5), leans = clamp(tilt, 0.0, 0.15);
    const vec3 some = clamp(colour, 0.0001, 1.0);
    const float sine_eye = clamp(dot(along, to_eye), -1.0, 1.0), sine_light = clamp(dot(along, to_light), -1.0, 1.0);
    const float cosine_eye = max(sqrt(1.0 - sine_eye * sine_eye), kHairShortest), cosine_light = max(sqrt(1.0 - sine_light * sine_light), kHairShortest);
    const float half_ = sqrt(max(0.5 + 0.5 * (cosine_eye * cosine_light + sine_eye * sine_light), 0.0001)), sum = (sine_eye + sine_light) / half_;
    const float slope_eye = sine_eye / cosine_eye, slope_light = sine_light / cosine_light;
    const float round_ = clamp((dot(to_eye, to_light) - sine_eye * sine_light) / (cosine_eye * cosine_light), -1.0, 1.0);
    const float near = sqrt(0.5 + 0.5 * round_), opposite = sqrt(0.5 - 0.5 * round_);
    const float bends = sqrt((kHairBends * kHairBends - 1.0) / (half_ * half_) + 1.0), in_glass = sqrt(1.0 - (1.0 - half_ * half_) / (kHairBends * kHairBends));

    const float turn = near / (bends - opposite), cosine_in = 1.0 / sqrt(1.0 + turn * turn), cosine_out = cosine_in * opposite - turn * cosine_in * near;
    const float passes = 1.0 - hair_mirrors(half_ * cosine_out);
    const float through_round = cosine_out > 0.001 ? passes * passes / (4.0 * (1.0 / max(cosine_out, 0.001) - 1.0 / (bends * cosine_in))) : 0.0;
    const float returned_all = max(1.0 - hair_mirrored_all(half_) - hair_through_all(half_), 0.0), narrow = 1.0 / (max(hair_wide(half_), 0.01) + 4.0 * even * even);
    const float returned_round = returned_all * exp(narrow * (round_ - 1.0)) * sqrt(narrow / kHairTurn) / (1.0 + 0.125 / narrow + 0.0703 / (narrow * narrow));

    const float by = 0.5 * kHairTurn / cosine_eye;
    const float wide = leans * hair_lost(slope_eye, cosine_eye, leans) * hair_lost(slope_light, cosine_light, leans) * (0.755 + 1.34 * leans) * cosine_light * 0.5;
    const float mirrored = by * near * 0.25 * hair_mirrors(half_ * near) * hair_along(sum, kHairLeansMirrored * leans, even, slope_eye, slope_light);
    const float through = by * through_round * hair_along(sum, kHairLeansThrough * leans, even * 0.5, slope_eye, slope_light);
    const float returned = by * returned_round * hair_along(sum, kHairLeansReturned * leans, even * 2.0, slope_eye, slope_light) + wide;
    return HairLight(vec3(mirrored), pow(some, vec3(cosine_in / (2.0 * in_glass))) * through, pow(some, vec3(0.93 / in_glass)) * returned);
}

// Among other hairs. `outward`: away from the head. `thick`: 0 a hair by itself, 1 in thick hair. `reached`: how much of the light comes here past other
// hairs; what walls and hats hide is taken off afterwards, for it does not scatter.
vec3 back_from_hair(vec3 colour, float rough, float tilt, vec3 along, vec3 to_eye, vec3 to_light, vec3 outward, float thick, float reached) {
    const HairLight lobes = hair_light(colour, rough, tilt, along, to_eye, to_light);
    const float sine_eye = min(abs(dot(along, to_eye)), 1.0), cosine_eye = sqrt(1.0 - sine_eye * sine_eye);
    const float faded = 1.0 / (1.0 + kHairLeansThrough * clamp(tilt, 0.0, 0.15) * sine_eye / max(cosine_eye, kHairShortest));  // as the lobe itself
    const float goes_through = max(hair_through_all(cosine_eye), 0.0) * faded;
    const float wanders = thick * (1.0 + dot(outward, to_light)) * (1.0 - reached + reached * goes_through * 0.5) * 0.25;
    return (lobes.mirrored + lobes.returned + lobes.through * (1.0 - thick * 0.5)) * reached + pow(clamp(colour, 0.0001, 1.0), vec3(2.0 - reached)) * wanders;
}
#endif

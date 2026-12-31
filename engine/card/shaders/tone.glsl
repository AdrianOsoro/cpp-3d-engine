// From light, which has no upper end, to what a screen can show, 0 to 1; and back. The same is in view/tone.cpp.
//
// It is AgX, after Troy Sobotka: the three colours are first mixed a little, so that a strong colour turns pale when it gets very bright instead of
// staying a flat patch; then the logarithm of each goes along a curve like that of film, steep in the middle and gentle at both ends. It reaches from 10
// stops below a middle grey to 5 above. Two things are ours, because plain AgX makes sunlight look dull: the middle is steeper, and a colour keeps most of
// its hue, where a curve for each colour alone turns orange into yellow.
const mat3 kMix = mat3(0.8423642, 0.0423298, 0.0423777, 0.0784229, 0.8785011, 0.0784373, 0.0792129, 0.0791691, 0.8791850), kApart = mat3(1.1970423, -0.0529041, -0.0529789, -0.0980173, 1.1518605, -0.0980398, -0.0990250, -0.0989564, 1.1510187);  // there and back
const mat3 kStrong = mat3(1.2954636, -0.0794774, -0.0795597, -0.1874084, 1.1874572, -0.1874332, -0.1080552, -0.1079798, 1.2669928), kLessStrong = mat3(0.7851129, 0.0578089, 0.0578524, 0.1363117, 0.8636556, 0.1363249, 0.0785754, 0.0785355, 0.8058227);  // back, but 1.1 times as far from grey
const float kDarkest = -12.4739312, kStops = 15.0;  // log2 of light
const float kOpen = 1.2;  // film needs a little more light than a screen for the same brightness
const float kSlope = 2.5454545, kScreen = 2.4, kKeepsHue = 0.6;
const vec2 kMiddle = vec2(0.6666667, 0.4894371);  // where the middle grey is on the curve
const vec2 kLow = vec2(0.5475486, 1.5), kHigh = vec2(0.6392457, 2.0);  // x: so that both ends of the curve are just reached; y: how suddenly it bends there

float film(float x) {
    const float way = kSlope * (x - kMiddle.x);
    const vec2 end = way > 0.0 ? kHigh : kLow;
    return kMiddle.y + way / pow(1.0 + pow(abs(way) / end.x, end.y), 1.0 / end.y);
}
float film_back(float y) {
    const float way = y - kMiddle.y;
    const vec2 end = way > 0.0 ? kHigh : kLow;
    return kMiddle.x + way / pow(max(1.0 - pow(abs(way) / end.x, end.y), 1e-6), 1.0 / end.y) / kSlope;
}

// The curve of every screen (sRGB): it gives dark colours more of the 256 steps, as eyes want it.
vec3 to_srgb(vec3 light) { return mix(light * 12.92, 1.055 * pow(light, vec3(1.0 / 2.4)) - 0.055, greaterThan(light, vec3(0.0031308))); }
vec3 from_srgb(vec3 shown) { return mix(shown / 12.92, pow((shown + 0.055) / 1.055, vec3(2.4)), greaterThan(shown, vec3(0.04045))); }

float least(vec3 v) { return min(v.r, min(v.g, v.b)); }
float most(vec3 v) { return max(v.r, max(v.g, v.b)); }

// What a screen sends out for this light, before its own curve.
vec3 on_film(vec3 light) {
    const vec3 x = clamp((log2(max(kMix * light, 1e-10)) - kDarkest) / kStops, 0.0, 1.0);
    const vec3 made = clamp(kStrong * pow(max(vec3(film(x.r), film(x.g), film(x.b)), 0.0), vec3(kScreen)), 0.0, 1.0);
    const float low = least(light), wide = most(light) - low;
    const vec3 true_hue = least(made) + (light - low) / max(wide, 1e-6) * (most(made) - least(made));  // as bright and as strong, but between the same two colours as the light
    return wide > 1e-6 ? mix(made, true_hue, kKeepsHue) : made;
}

// An exposure below 0 means as much without the film: the light as it is, cut off at white. That is for measuring and for comparing.
vec3 to_screen(vec3 light, float exposure) { return to_srgb(exposure < 0.0 ? clamp(light * -exposure, 0.0, 1.0) : on_film(light * exposure * kOpen)); }

// The light that to_screen() turns into this colour, for things that must look exactly so, such as lines for finding faults. What is nearly white
// would need so much light that it glows, so it gets a little less.
vec3 to_light(vec3 shown, float exposure) {
    const vec3 wanted = from_srgb(min(shown, 0.99));
    if (exposure < 0.0) {
        return wanted / -exposure;
    }
    vec3 aim = wanted, light;
    for (int i = 0; i < 6; ++i) {  // the hue cannot be reckoned backwards, so it gets closer in steps
        const vec3 y = pow(max(kLessStrong * aim, 0.0), vec3(1.0 / kScreen));
        light = kApart * exp2(vec3(film_back(y.r), film_back(y.g), film_back(y.b)) * kStops + kDarkest);
        aim = clamp(aim + wanted - on_film(light), 0.0, 1.0);
    }
    return light / (exposure * kOpen);
}

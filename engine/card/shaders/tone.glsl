// From light, which has no upper end, to what a screen can show, 0 to 1; and back. The same is in view/daylight.cpp.
// It is the upper part of "PBR Neutral" of the Khronos Group: whatever is not very bright keeps the colour it has, so brick stays
// brick. Only the brightest part is pressed together below 1, and turns whiter the brighter it is.
const float kFrom = 0.76, kRest = 1.0 - kFrom, kPale = 0.15;

vec3 to_screen(vec3 light, float exposure) {
    light *= exposure;
    const float peak = max(light.r, max(light.g, light.b));
    if (peak >= kFrom) {
        const float pressed = 1.0 - kRest * kRest / (peak + kRest - kFrom);
        const float pale = 1.0 - 1.0 / (kPale * (peak - pressed) + 1.0);
        light = mix(light * (pressed / peak), vec3(pressed), pale);
    }
    return pow(clamp(light, 0.0, 1.0), vec3(1.0 / 2.2));
}

// The light that to_screen() turns into this colour, for things that must look exactly so, such as lines for finding faults.
// Full white would need endless light, so it gets nearly all: 252 of 255. Nearer to it the light would be so strong that it glows, and
// for pure red the green and blue would be so far below 0 that 16 bits no longer hold them exactly.
vec3 to_light(vec3 shown, float exposure) {
    vec3 light = pow(min(shown, 0.99), vec3(2.2));
    const float pressed = max(light.r, max(light.g, light.b));
    if (pressed >= kFrom) {
        const float peak = kRest * kRest / (1.0 - pressed) - kRest + kFrom;
        const float pale = 1.0 - 1.0 / (kPale * (peak - pressed) + 1.0);
        light = (light - pressed * pale) / (1.0 - pale) * (peak / pressed);
    }
    return light / exposure;
}

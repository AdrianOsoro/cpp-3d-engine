#include "grain.glsl"
// Holes that a picture cuts into a surface: hair, leaves, a fence. Where its fourth number is below `cut`, there is nothing. That gives a sharp edge from
// near by. In the smaller pictures, for afar, what is there is mixed with the nothing beside it: thin hair would fall below `cut` everywhere and vanish at
// once. There the fourth number is what it says, the part that is covered.

// How much of a pixel is covered, from 0 to 1. With MAPPED the picture's number is only a part of how much is there: `others` are multiplied with it.
#ifdef MAPPED
float covered_part(sampler2DArray picture, vec3 at, float cut, float others) {
    const float far = smoothstep(0.5, 2.0, textureQueryLod(picture, at.xy).x);
    const float there = texture(picture, at).a * others, over_edge = there - cut;
#else
float covered_part(sampler2DArray picture, vec3 at, float cut) {
    const float far = smoothstep(0.5, 2.0, textureQueryLod(picture, at.xy).x);
    const float there = texture(picture, at).a, over_edge = there - cut;
#endif
    return mix(clamp(over_edge / max(fwidth(over_edge), 1e-4) + 0.5, 0.0, 1.0), there, far);
}

// From 0 to 1, evenly, and as unlike its neighbours as can be: Jimenez, "Next generation post processing in Call of Duty: Advanced Warfare", 2014. With
// only one sample a pixel is there or not, so each needs a limit of its own (Wyman and McGuire, "Hashed alpha testing", 2017).
float limit_of(vec2 pixel) { return grain(pixel); }

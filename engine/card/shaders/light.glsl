// The light on a face. It only puts together what the other files work out; software_painter.cpp does the same sums, and card_test
// compares the two.
#include "cubes.glsl"
#include "sky.glsl"
#include "shadow.glsl"

// `corners`: how much of the light from around (the sky, and what stands before it) reaches this point, 1 in the open. The sun's light
// does not care about corners.
vec3 lit(vec3 colour, uint side, vec3 from_eye, float corners) {
    vec3 outward = vec3(0.0);
    outward[side >> 1] = (side & 1u) == 0u ? 1.0 : -1.0;
    float sun = max(0.0, dot(frame.to_sun.xyz, outward));
    if (sun > 0.0) {  // a face turned away from the sun has none of its light to lose
        sun *= sun_arrives(from_eye);
    }
    vec3 light = frame.sun_light.rgb * sun + frame.sky_light[side].rgb * corners;
    const float far = length(from_eye);
    if (far < 200.0) {
        // Each block a little lighter or darker, so that near ones can be told apart.
        const float chance = float(mix_up(cube_at(from_eye, outward, 1)) & 0xffu) / 255.0;
        light *= 1.0 + (chance - 0.5) * 0.16 * (1.0 - far / 200.0);
    }
    return hazy(colour * light, from_eye);
}

// The light on a face. It only puts together what the other files work out; software_painter.cpp does the same sums, and card_test
// compares the two.
#include "cubes.glsl"
#include "sky.glsl"
#include "shadow.glsl"
#include "surface.glsl"
#include "lamps.glsl"

// A wall that hides the sky from a point sends it some light instead, the more the paler it is: so a white corner is hardly darker
// than a white floor, and a black one is much darker. `open` is how much is not hidden, `colour` how much of the light the material
// throws back. Near things are mostly of one material, so its own colour stands for all. The curve was fitted to pictures in which
// light went from wall to wall three times: Jimenez, Wu, Pesce and Jarabo, "Practical Realtime Strategies for Accurate Indirect
// Occlusion" (2016), equation 10; max() is from their talk of the same year. corners.cpp does the same.
vec3 with_light_thrown_back(float open, vec3 colour) {
    const vec3 a = 2.0404 * colour - 0.3324, b = -4.7951 * colour + 0.6417, c = 2.7552 * colour + 0.6903;
    return clamp(((open * a + b) * open + c) * open, open, 1.0);  // their numbers are rounded: for white they reach 1.0001
}

// `corners`: how much of the light from around (the sky, and what stands before it) reaches this point, 1 in the open. The sun's light
// does not care about corners.
// `side`: where the flat face itself looks, which is not `normal` on something that only seems round.
// Returns the light that goes on to the eye; surface.cpp has the same as thrown_back().
vec3 light_from(vec3 colour, vec2 look, vec3 normal, vec3 side, vec3 from_eye, float corners, bool of_model) {
    const vec3 to_eye = -normalize(from_eye);
    vec3 sun = back_from_sun(colour, look, normal, to_eye, frame.to_sun.xyz);
    if (dot(frame.to_sun.xyz, normal) > 0.0) {  // a face turned away from the sun has none of its light to lose
        sun *= sun_arrives(from_eye, side, normal, of_model);
    }
    const float across = max(dot(normal, to_eye), 1e-4);
    vec3 mirrored, inside;
    back_from_around(colour, look, across, mirrored, inside);
    const vec3 around = sky_light_on(normal) * inside + mirrored_from(normal * (2.0 * across) - to_eye, look.x) * mirrored;
    return frame.sun_light.rgb * sun + around * with_light_thrown_back(corners, colour) + light_of_lamps(colour, look, normal, from_eye);
}

// A face of a block.
vec3 lit(vec3 colour, vec2 look, uint side, vec3 from_eye, float corners) {
    vec3 outward = vec3(0.0);
    outward[side >> 1] = (side & 1u) == 0u ? 1.0 : -1.0;
    vec3 light = light_from(colour, look, outward, outward, from_eye, corners, false);
    const float far = length(from_eye);
    if (far < 200.0) {
        // Each block a little lighter or darker, so that near ones can be told apart.
        const float chance = float(mix_up(cube_at(from_eye, outward, 1)) & 0xffu) / 255.0;
        light *= 1.0 + (chance - 0.5) * 0.16 * (1.0 - far / 200.0);
    }
    return hazy(light, from_eye);
}

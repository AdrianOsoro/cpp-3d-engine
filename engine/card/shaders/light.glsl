// The light on a face. It only puts together what the other files work out; software_painter.cpp does the same sums, and card_test
// compares the two.
#include "cubes.glsl"
#include "sky.glsl"
#include "shadow.glsl"

// A wall that hides the sky from a point sends it some light instead, the more the paler it is: so a white corner is hardly darker
// than a white floor, and a black one is much darker. `open` is how much is not hidden, `colour` how much of the light the material
// throws back. Near things are mostly of one material, so its own colour stands for all. The curve was fitted to pictures in which
// light went from wall to wall three times: Jimenez, Wu, Pesce and Jarabo, "Practical Realtime Strategies for Accurate Indirect
// Occlusion" (2016), equation 10; max() is from their talk of the same year. corners.cpp does the same.
vec3 with_light_thrown_back(float open, vec3 colour) {
    const vec3 a = 2.0404 * colour - 0.3324, b = -4.7951 * colour + 0.6417, c = 2.7552 * colour + 0.6903;
    return clamp(((open * a + b) * open + c) * open, open, 1.0);  // their numbers are rounded: for white they reach 1.0001
}

// The sky's light on a face that looks anywhere: the light on the three sides nearest to it, by how far it turns to each. The squares
// add up to 1, so a face that looks straight to one side gets exactly that side's.
vec3 sky_light_on(vec3 normal) {
    const vec3 share = normal * normal;
    return frame.sky_light[normal.x >= 0.0 ? 0 : 1].rgb * share.x + frame.sky_light[normal.y >= 0.0 ? 2 : 3].rgb * share.y + frame.sky_light[normal.z >= 0.0 ? 4 : 5].rgb * share.z;
}

// `corners`: how much of the light from around (the sky, and what stands before it) reaches this point, 1 in the open. The sun's light
// does not care about corners.
// `side`: where the flat face itself looks, which is not `normal` on something that only seems round.
vec3 light_on(vec3 colour, vec3 normal, vec3 side, vec3 from_eye, float corners, bool of_model) {
    float sun = max(0.0, dot(frame.to_sun.xyz, normal));
    if (sun > 0.0) {  // a face turned away from the sun has none of its light to lose
        sun *= sun_arrives(from_eye, side, of_model);
    }
    return frame.sun_light.rgb * sun + sky_light_on(normal) * with_light_thrown_back(corners, colour);
}

// A face of a block.
vec3 lit(vec3 colour, uint side, vec3 from_eye, float corners) {
    vec3 outward = vec3(0.0);
    outward[side >> 1] = (side & 1u) == 0u ? 1.0 : -1.0;
    vec3 light = light_on(colour, outward, outward, from_eye, corners, false);
    const float far = length(from_eye);
    if (far < 200.0) {
        // Each block a little lighter or darker, so that near ones can be told apart.
        const float chance = float(mix_up(cube_at(from_eye, outward, 1)) & 0xffu) / 255.0;
        light *= 1.0 + (chance - 0.5) * 0.16 * (1.0 - far / 200.0);
    }
    return hazy(colour * light, from_eye);
}

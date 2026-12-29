// Light, haze and sky: the same sums as in software_painter.cpp, and card_test compares the two.
#include "cubes.glsl"

const vec3 kSun = normalize(vec3(-0.55, 0.85, 0.62));
const float kHazeDistance = 6000.0;

vec3 sky(float up) {
    return vec3(0.72, 0.82, 0.93) - vec3(0.48, 0.37, 0.11) * clamp(up * 1.6, 0.0, 1.0);
}

vec3 hazy(vec3 colour, float far) {
    return mix(colour, sky(0.0), 0.75 * (1.0 - exp(-far / kHazeDistance)));
}

// Needs shadow.glsl before it.
#ifdef HAS_SHADOWS
vec3 lit(vec3 colour, bool glows, uint side, vec3 from_eye) {
    const float far = length(from_eye);
    if (!glows) {
        const uint axis = side >> 1;
        const float direction = (side & 1u) == 0u ? 1.0 : -1.0;
        vec3 outward = vec3(0.0);
        outward[axis] = direction;
        float sun = max(0.0, dot(kSun, outward));
        if (sun > 0.0) {  // a face turned away from the sun is dark anyway
            sun *= sun_arrives(from_eye, outward);
        }
        const float open = 0.62 + 0.38 * outward.y;
        vec3 light = vec3(2.1, 1.9, 1.55) * sun + vec3(0.52, 0.62, 0.80) * open + vec3(0.10, 0.09, 0.08);
        if (far < 200.0) {
            // Each block a little lighter or darker, so that near ones can be told apart.
            const float chance = float(mix_up(cube_at(from_eye, outward, 1)) & 0xffu) / 255.0;
            light *= 1.0 + (chance - 0.5) * 0.16 * (1.0 - far / 200.0);
        }
        colour *= light;
    }
    return hazy(colour, far);
}
#endif

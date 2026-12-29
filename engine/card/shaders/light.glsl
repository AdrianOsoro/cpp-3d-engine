// Light, haze and sky: the same sums as in software_painter.cpp, and card_test compares the two.
const vec3 kSun = normalize(vec3(-0.55, 0.85, 0.62));
const float kHazeDistance = 6000.0;

uint mix_up(ivec3 at) {
    uint h = uint(at.x) * 0x8da6b343u ^ uint(at.y) * 0xd8163841u ^ uint(at.z) * 0xcb1ab31fu;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    return h ^ h >> 15;
}

vec3 sky(float up) {
    return vec3(0.72, 0.82, 0.93) - vec3(0.48, 0.37, 0.11) * clamp(up * 1.6, 0.0, 1.0);
}

// Which small cube of the world a point on a face lies in, `parts` to a metre. It looks a little behind the face, because
// the face itself is the border of two.
ivec3 cube_at(vec3 from_eye, vec3 outward, int parts) {
    return frame.eye_metres.xyz * parts + ivec3(floor((frame.eye_rest.xyz + from_eye - outward * 0.01) * float(parts)));
}

vec3 hazy(vec3 colour, float far) {
    return mix(colour, sky(0.0), 0.75 * (1.0 - exp(-far / kHazeDistance)));
}

// `corners` is the share of the sky's light that corners leave, see corners.glsl. The sun's own light comes from one side and
// does not care for them.
vec3 lit(vec3 colour, bool glows, uint side, vec3 from_eye, float corners) {
    const float far = length(from_eye);
    if (!glows) {
        const uint axis = side >> 1;
        const float direction = (side & 1u) == 0u ? 1.0 : -1.0;
        vec3 outward = vec3(0.0);
        outward[axis] = direction;
        const float sun = max(0.0, dot(kSun, outward));
        const float open = 0.62 + 0.38 * outward.y;
        vec3 light = vec3(2.1, 1.9, 1.55) * sun + (vec3(0.52, 0.62, 0.80) * open + vec3(0.10, 0.09, 0.08)) * corners;
        if (far < 200.0) {
            // Each block a little lighter or darker, so that near ones can be told apart.
            const float chance = float(mix_up(cube_at(from_eye, outward, 1)) & 0xffu) / 255.0;
            light *= 1.0 + (chance - 0.5) * 0.16 * (1.0 - far / 200.0);
        }
        colour *= light;
    }
    return hazy(colour, far);
}

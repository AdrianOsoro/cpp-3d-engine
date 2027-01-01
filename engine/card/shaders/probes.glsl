// The light from around on a dull face, from the grid of view/bounced_light.hpp: look_up() there does the same. Needs `frame` and surface.glsl.
// PROBES_AT says where the grid lies.
// x and z lie in each picture. The pictures: a row upwards for light from the east, then one for the west and so on, as Side has them. The fourth number:
// whether the probe counts, and the light of one that does not is 0. So a mean of neighbours, divided by the mean of that, is the mean of those that do.
layout(set = 2, binding = PROBES_AT) uniform sampler2DArray probes;

vec4 probes_on(int side, vec3 at) {
    const vec2 size = vec2(textureSize(probes, 0).xy);
    const float high = frame.probes_size.y, below = min(floor(at.y), high - 2.0), first = float(side) * high + below;
    const vec2 on_picture = (at.xz + 0.5) / size;
    return mix(textureLod(probes, vec3(on_picture, first), 0.0), textureLod(probes, vec3(on_picture, first + 1.0), 0.0), at.y - below);
}

// `side`: where the flat face itself looks. Its light is looked up a little before it, or probes behind it would count. `open`: how much of the sky reaches the
// point, as the cells know it. That is for where there are no probes: they have seen for themselves what stands before the sky.
vec3 light_around_on(vec3 from_eye, vec3 side, vec3 normal, float open) {
    const vec3 sky = sky_light_on(normal) * open;
    if (frame.probes_low.w == 0.0) {
        return sky;
    }
    const vec3 at = (from_eye - frame.probes_low.xyz) * frame.probes_low.w + side * 0.3, last = frame.probes_size.xyz - 1.0;
    const vec3 beyond = max(-at, at - last);
    const float inside = clamp(1.5 - max(beyond.x, max(beyond.y, beyond.z)), 0.0, 1.0);
    if (inside == 0.0) {
        return sky;
    }
    const vec3 held = clamp(at, vec3(0.0), last), share = normal * normal;
    const vec4 found = probes_on(normal.x >= 0.0 ? 0 : 1, held) * share.x + probes_on(normal.y >= 0.0 ? 2 : 3, held) * share.y + probes_on(normal.z >= 0.0 ? 4 : 5, held) * share.z;
    return found.a < 1.0 / 256.0 ? sky : mix(sky, found.rgb / found.a, inside);
}
vec3 light_around_on(vec3 from_eye, vec3 side, vec3 normal) { return light_around_on(from_eye, side, normal, 1.0); }

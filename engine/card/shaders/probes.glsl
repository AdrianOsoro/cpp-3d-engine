// The light from around on a dull face, from the two grids of view/bounced_light.hpp: light_on() there does the same. Needs `frame` and surface.glsl.
// PROBES_AT says where the grids lie.
// x and z lie in each picture. The pictures: a row upwards for light from the east, then one for the west and so on, as Side has them; first all of the fine
// grid, then all of the coarse one. The fourth number: whether the probe counts, and the light of one that does not is 0. So a mean of neighbours, divided by
// the mean of that, is the mean of those that do.
layout(set = 2, binding = PROBES_AT) uniform sampler2DArray probes;

vec4 probes_on(int side, vec3 at, float high, float first) {
    const vec2 size = vec2(textureSize(probes, 0).xy);
    const float below = min(floor(at.y), high - 2.0), layer = first + float(side) * high + below;
    const vec2 on_picture = (at.xz + 0.5) / size;
    return mix(textureLod(probes, vec3(on_picture, layer), 0.0), textureLod(probes, vec3(on_picture, layer + 1.0), 0.0), at.y - below);
}

// From one grid. `low`, `size`: as `frame` has them; `first`: of its pictures; `slowly`: there is another one round it. w: how much of it counts.
vec4 from_grid(vec3 from_eye, vec3 side, vec3 normal, vec4 low, vec3 size, float first, bool slowly) {
    const vec3 at = (from_eye - low.xyz) * low.w + side * 0.3, last = size - 1.0, beyond = max(-at, at - last);
    const vec2 steps = slowly ? clamp(last.xz * 0.6, 1.0, 16.0) : vec2(1.0), holds = (0.5 + steps - beyond.xz) / steps;
    const float inside = clamp(min(1.5 - beyond.y, min(holds.x, holds.y)), 0.0, 1.0);
    if (inside == 0.0) {
        return vec4(0.0);
    }
    const vec3 held = clamp(at, vec3(0.0), last), share = normal * normal;
    const vec4 found = probes_on(normal.x >= 0.0 ? 0 : 1, held, size.y, first) * share.x + probes_on(normal.y >= 0.0 ? 2 : 3, held, size.y, first) * share.y + probes_on(normal.z >= 0.0 ? 4 : 5, held, size.y, first) * share.z;
    return found.a < 1.0 / 256.0 ? vec4(0.0) : vec4(found.rgb / found.a, inside);
}

// `side`: where the flat face itself looks. Its light is looked up a little before it, or probes behind it would count. `open`: how much of the sky reaches the
// point, as the cells know it. That is for where there are no probes: they have seen for themselves what stands before the sky.
vec3 light_around_on(vec3 from_eye, vec3 side, vec3 normal, float open) {
    vec4 fine = vec4(0.0);
    if (frame.probes_low.w != 0.0) {
        fine = from_grid(from_eye, side, normal, frame.probes_low, frame.probes_size.xyz, 0.0, frame.wide_low.w != 0.0);
        if (fine.w == 1.0) {
            return fine.rgb;
        }
    }
    vec3 round = sky_light_on(normal) * open;
    if (frame.wide_low.w != 0.0) {
        const vec4 wide = from_grid(from_eye, side, normal, frame.wide_low, frame.wide_size.xyz, 6.0 * frame.probes_size.y, true);
        round = mix(round, wide.rgb, wide.w);
    }
    return mix(round, fine.rgb, fine.w);
}
vec3 light_around_on(vec3 from_eye, vec3 side, vec3 normal) { return light_around_on(from_eye, side, normal, 1.0); }

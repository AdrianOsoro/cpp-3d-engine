// How much of the sun's light arrives at a point: 1 in the open, 0 in a shadow, something between at a shadow's edge.
// A shadow map is a picture taken from the sun. Each of its points (a texel) holds how far away the first thing is that a ray
// meets. If a point on a face lies further away than that, something is in between: it lies in the shadow.
layout(set = 2, binding = 0) uniform sampler2DArray sun_maps;
layout(set = 3, binding = 1) uniform Suns {
    vec4 sun_right, sun_up, sun_away;  // the directions of the maps; w of the first: how many maps there are, 0 for no shadows
    vec4 sun_reach;                    // shares of a map's radius: only this map up to x, none of it from y on; z: see kDeep
    vec4 sun_shift[4];                 // from the middle of each map to the eye, along those directions; w: its radius in metres
};

// How much each of four texels in a row counts, for a point `part` of the way from the second to the third. They glide smoothly
// into one another, so an edge is soft and shows no steps (a "cubic B-spline").
vec4 weights(float part) {
    const float rest = 1.0 - part;
    const vec2 inner = vec2(4.0) - vec2(6.0 - 3.0 * part, 6.0 - 3.0 * rest) * vec2(part * part, rest * rest);
    return vec4(rest * rest * rest, inner, part * part * part) / 6.0;
}

// `at` counts from the middle of map `i`: right, up, away. `steeper`: how much deeper the face gets for each metre right and up.
float lit_in_map(int i, vec3 at, vec2 steeper) {
    const float radius = sun_shift[i].w, texels = float(textureSize(sun_maps, 0).x), deep = radius * sun_reach.z;
    const float metres = 2.0 * radius / texels;  // the width of one texel
    const vec2 place = (at.xy / radius * 0.5 + 0.5) * texels - 0.5;  // whole numbers are the middles of texels
    const vec2 first = floor(place), part = place - first;
    const vec4 across = weights(part.x), down = weights(part.y);
    // A face must not throw a shadow onto itself. Usually one moves the point towards the sun until that stops, but then light
    // creeps in under walls. Our faces are flat, so we know exactly how deep this very face lies at each of the texels, and
    // compare with that. Only the rounding of the numbers in the map (16 bits) is left to be allowed for.
    const float allowed = 2.0 * deep / 65535.0 + 0.02 * metres;
    const float here = at.z - allowed;
    float lit = 0.0;
    for (int y = 0; y < 2; ++y) {
        for (int x = 0; x < 2; ++x) {
            const ivec2 block = 2 * ivec2(x, y);
            // Four depths at once. The card gives them going round; `wzxy` puts them row by row.
            const vec4 depth = (textureGather(sun_maps, vec3((first + vec2(block)) / texels, float(i))).wzxy * 2.0 - 1.0) * deep;
            const vec2 low = vec2(block) - 1.0 - part, high = low + 1.0;  // from the point to those texels
            const vec4 face = here + metres * (steeper.x * vec4(low.x, high.x, low.x, high.x) + steeper.y * vec4(low.y, low.y, high.y, high.y));
            const vec4 count = vec4(across[block.x], across[block.x + 1], across[block.x], across[block.x + 1]) *
                               vec4(down[block.y], down[block.y], down[block.y + 1], down[block.y + 1]);
            lit += dot(count, vec4(lessThan(face, depth)));
        }
    }
    return lit;
}

float sun_arrives(vec3 from_eye, vec3 outward) {
    const int maps = int(sun_right.w);
    const vec3 here = vec3(dot(from_eye, sun_right.xyz), dot(from_eye, sun_up.xyz), dot(from_eye, sun_away.xyz));
    const vec3 facing = vec3(dot(outward, sun_right.xyz), dot(outward, sun_up.xyz), dot(outward, sun_away.xyz));
    const vec2 steeper = -facing.xy / facing.z;
    for (int i = 0; i < maps; ++i) {
        const float out_there = max(max(abs(here.x), abs(here.y)), abs(here.z) / sun_reach.z) / sun_shift[i].w;
        if (out_there < sun_reach.y) {
            const float lit = lit_in_map(i, here + sun_shift[i].xyz, steeper);
            const float next = smoothstep(sun_reach.x, sun_reach.y, out_there);
            if (next == 0.0) {
                return lit;
            }
            return mix(lit, i + 1 < maps ? lit_in_map(i + 1, here + sun_shift[i + 1].xyz, steeper) : 1.0, next);
        }
    }
    return 1.0;  // further away than all maps reach
}

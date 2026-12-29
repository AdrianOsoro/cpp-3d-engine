// How much of the sun's light arrives at a point: 1 in the open, 0 in a shadow, something between at a shadow's edge.
//
// A shadow map is a floor plan of the land, see view/sun_view.hpp. Everything is slid along the sun's rays down to the ground, so
// all that lies on one ray comes to lie on one point of the plan (a texel). There it says how far along the ray the first
// thing is. Is our point further along than that? Then something stands between it and the sun.
layout(set = 2, binding = 1) uniform sampler2DArray sun_maps;
layout(set = 3, binding = 1) uniform Suns {
    vec4 sun_reach;     // shares of a map's radius: only this map up to x, none of it from y on; z: how many radii it is deep. w: how many maps there are, 0 for no shadows
    // The rest is told for each map, because each keeps to the sun as it stood when that map was drawn.
    vec4 sun_right[4];  // dot(place, this) says how far right on the plan a place lies
    vec4 sun_up[4];     // how far up. w: how steep faces are that rise to the right, see lit_in_map
    vec4 sun_away[4];   // how far along the rays. w: how steep those are that rise upwards
    vec4 sun_shift[4];  // from the map's middle to the eye, on the plan; w: its radius in metres
};

// How much each of four texels in a row counts, for a point `part` of the way from the second to the third. They glide smoothly
// into one another, so an edge is soft and shows no steps (a "cubic B-spline").
vec4 weights(float part) {
    const float rest = 1.0 - part;
    const vec2 inner = vec2(4.0) - vec2(6.0 - 3.0 * part, 6.0 - 3.0 * rest) * vec2(part * part, rest * rest);
    return vec4(rest * rest * rest, inner, part * part * part) / 6.0;
}

// `at` is a point on the plan, from the middle of map `i`: right, up, along the rays.
float lit_in_map(int i, vec3 at) {
    const float radius = sun_shift[i].w, texels = float(textureSize(sun_maps, 0).x), deep = radius * sun_reach.z;
    const float metres = 2.0 * radius / texels;  // the width of one texel
    const vec2 place = (at.xy / radius * 0.5 + 0.5) * texels - 0.5;  // whole numbers are the middles of texels
    const vec2 first = floor(place), part = place - first;
    const vec4 across = weights(part.x), down = weights(part.y);
    // Only the rounding of the numbers in the map (16 bits) has to be allowed for.
    const float here = at.z - 2.0 * deep / 65535.0 - 0.02 * metres;
    float lit = 0.0;
    for (int y = 0; y < 2; ++y) {
        for (int x = 0; x < 2; ++x) {
            const ivec2 block = 2 * ivec2(x, y);
            // Four depths at once. The card gives them going round; `wzxy` puts them row by row.
            const vec4 depth = (textureGather(sun_maps, vec3((first + vec2(block)) / texels, float(i))).wzxy * 2.0 - 1.0) * deep;
            const vec2 low = (vec2(block) - 1.0 - part) * metres, high = low + metres;  // from the point to those texels
            // These texels lie beside the point, and a lit face must not throw a shadow onto itself, nor onto one that it meets
            // in a corner. Every lit face is of one of three sorts: flat on the plan, rising to the right, or rising upwards. If
            // all three began right here, this is how near to the sun they could come at each texel. Only what is nearer still
            // stands in the light. That is exact for blocks, so no light creeps in under a wall either.
            const vec4 corner = min(vec4(0.0), min(sun_up[i].w * vec4(low.x, high.x, low.x, high.x), sun_away[i].w * vec4(low.y, low.y, high.y, high.y)));
            const vec4 count = vec4(across[block.x], across[block.x + 1], across[block.x], across[block.x + 1]) *
                               vec4(down[block.y], down[block.y], down[block.y + 1], down[block.y + 1]);
            lit += dot(count, vec4(lessThan(here + corner, depth)));
        }
    }
    return lit;
}

// Where a point lies on the plan of map `i`, counted from the eye.
vec3 on_plan(int i, vec3 from_eye) { return vec3(dot(from_eye, sun_right[i].xyz), dot(from_eye, sun_up[i].xyz), dot(from_eye, sun_away[i].xyz)); }

float sun_arrives(vec3 from_eye) {
    const int maps = int(sun_reach.w);
    for (int i = 0; i < maps; ++i) {
        const vec3 here = on_plan(i, from_eye);
        const float out_there = max(max(abs(here.x), abs(here.y)), abs(here.z) / sun_reach.z) / sun_shift[i].w;
        if (out_there < sun_reach.y) {
            const float lit = lit_in_map(i, here + sun_shift[i].xyz);
            const float next = smoothstep(sun_reach.x, sun_reach.y, out_there);
            if (next == 0.0) {
                return lit;
            }
            return mix(lit, i + 1 < maps ? lit_in_map(i + 1, on_plan(i + 1, from_eye) + sun_shift[i + 1].xyz) : 1.0, next);
        }
    }
    return 1.0;  // further away than all maps reach
}

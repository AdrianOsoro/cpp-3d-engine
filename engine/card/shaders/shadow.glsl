// How much of the sun's light arrives at a point: 1 in the open, 0 in a shadow, something between at a shadow's edge.
//
// A shadow map is a floor plan of the land, see view/sun_view.hpp. Everything is slid along the sun's rays down to the ground, so
// all that lies on one ray comes to lie on one point of the plan (a texel). There it says how far along the ray the first
// thing is. Is our point further along than that? Then something stands between it and the sun.
#ifdef SHADOWS_FOR_CORNERS  // SDL numbers what a program for corners reads in another way
layout(set = 0, binding = 0) uniform sampler2DArray sun_maps;
layout(set = 0, binding = 1) uniform sampler2DArray moving_maps;
#define SUNS_SET 1
#else
#define SUNS_SET 3
layout(set = 2, binding = 1) uniform sampler2DArray sun_maps;
layout(set = 2, binding = 2) uniform sampler2DArray moving_maps;  // the same with only what moves: people, loose boxes. Behind those come the sheets of lamps
#endif
const int kLandMaps = 4, kMovingMaps = 3;
layout(set = SUNS_SET, binding = 1) uniform Suns {
    // Shares of a map's radius: only this map up to x, none of it from y on. z: how many radii it is deep. w: how many maps there are,
    // 0 for no shadows.
    vec4 sun_reach;
    // The rest is told for each map, because each keeps to the sun as it stood when that map was drawn. First those of the land, then
    // those of what moves.
    vec4 sun_right[7];  // dot(place, this) says how far right on the plan a place lies. w: which sheet the map is on
    vec4 sun_up[7];     // how far up. w: how steep faces are that rise to the right, see lit_in_map
    vec4 sun_away[7];   // how far along the rays. w: how steep those are that rise upwards
    vec4 sun_shift[7];  // from the map's middle to the eye, on the plan; w: its radius in metres
    vec4 moving_area[3];  // the part of the plan that moving things can darken, counted from the eye: left, below, right, above
};

// How much each of four texels in a row counts, for a point `part` of the way from the second to the third. They glide smoothly
// into one another, so an edge is soft and shows no steps (a "cubic B-spline").
vec4 weights(float part) {
    const float rest = 1.0 - part;
    const vec2 inner = vec2(4.0) - vec2(6.0 - 3.0 * part, 6.0 - 3.0 * rest) * vec2(part * part, rest * rest);
    return vec4(rest * rest * rest, inner, part * part * part) / 6.0;
}

// `at` is a point on the plan, from the middle of map `i`: right, up, along the rays. `maps` has the map on one of its sheets. `steep`:
// how much further along the rays the faces round the point get for each metre to the right, and up. `one_face`: that is
// one slanting face and not two upright ones, and `next` is the same for the face that it bends into.
float lit_in_map(sampler2DArray maps, int i, vec3 at, vec2 steep, vec2 next, bool one_face) {
    const float radius = sun_shift[i].w, texels = float(textureSize(maps, 0).x), deep = radius * sun_reach.z;
    const float metres = 2.0 * radius / texels;  // the width of one texel
    const vec2 place = (at.xy / radius * 0.5 + 0.5) * texels - 0.5;  // whole numbers are the middles of texels
    const vec2 first = floor(place), part = place - first;
    const vec4 across = weights(part.x), down = weights(part.y);
    // The rounding of the numbers in the map (16 bits) has to be allowed for. And each rectangle of a block is drawn a hair larger (kGrow in
    // shadows.cpp), so at an edge the next side stands out before this one by that hair, and is nearer to the sun by as much as it is steep.
    const float hair = one_face ? 0.0 : 0.04 * max(abs(steep.x), abs(steep.y));
    // Something finely made and round, like the side of a car, has several triangles within these texels, and where it is hollow the third stands out
    // before the planes of the first two. That is a matter of millimetres, but more the steeper it is. What is flat needs none of it.
    const float hollow = one_face ? 0.35 * length(steep) * smoothstep(0.0, 0.01, length(next - steep)) : 0.0;
    const float here = at.z - 2.0 * deep / 65535.0 - (0.02 + hair + hollow) * metres;
    // Sixteen depths, four at once: blocks[0] is lower left, [1] lower right, [2] upper left, [3] upper right. The card gives the
    // four going round; `wzxy` puts them row by row.
    vec4 blocks[4];
    for (int k = 0; k < 4; ++k) {
        const vec2 corner = first + 2.0 * vec2(k & 1, k >> 1);
        blocks[k] = (textureGather(maps, vec3(corner / texels, sun_right[i].w)).wzxy * 2.0 - 1.0) * deep;
    }
    // These texels lie beside the point, and a lit face must not throw a shadow onto itself, nor onto one that it meets in a corner.
    // Every lit face is of one of three sorts: flat on the plan, rising to the right, or rising upwards. If all three began right
    // here, this is how near to the sun they could come at each texel. Only what is nearer still stands in the light.
    //
    // A model has one sort of its own, see steepness(). Whatever is convex lies behind the plane of each of its faces, so this is enough. Land is
    // not convex: in a hollow its next triangle rises above the plane of this one. So that plane counts as well. At a corner
    // several meet and bend other ways too, by about as much: `sideways`. On what is flat all this is nothing.
    //
    // But when the sun shines almost along one sort, that sort rises many metres in one texel, and whole walls would be forgiven. So
    // first the one texel is asked that lies where neither sort can rise. If it is dark the point is in a shadow, and nothing is forgiven.
    const ivec2 safe = ivec2(steep.x > 0.0 ? 2 : 1, steep.y > 0.0 ? 2 : 1);  // its column and row
    // Only what this face bends into may still rise there, by a little.
    const vec2 to_safe = (vec2(safe) - 1.0 - part) * metres;
    const float sideways = one_face ? length(next - steep) : 0.0;
    const float bends = one_face ? clamp(dot(next, to_safe) - sideways * length(to_safe), -metres, 0.0) : 0.0;
    const float forgives = here + bends < blocks[(safe.x >> 1) + 2 * (safe.y >> 1)][(safe.x & 1) + 2 * (safe.y & 1)] ? 1.0 : 0.0;
    float lit = 0.0;
    for (int k = 0; k < 4; ++k) {
        const ivec2 block = 2 * ivec2(k & 1, k >> 1);
        const vec2 low = (vec2(block) - 1.0 - part) * metres, high = low + metres;  // from the point to those texels
        const vec4 by_x = steep.x * vec4(low.x, high.x, low.x, high.x), by_y = steep.y * vec4(low.y, low.y, high.y, high.y);
        vec4 corner = min(vec4(0.0), one_face ? by_x + by_y : min(by_x, by_y));
        if (sideways > 0.0) {
            const vec4 next_x = next.x * vec4(low.x, high.x, low.x, high.x), next_y = next.y * vec4(low.y, low.y, high.y, high.y);
            const vec4 far = sqrt(vec4(low.x * low.x, high.x * high.x, low.x * low.x, high.x * high.x) + vec4(low.y * low.y, low.y * low.y, high.y * high.y, high.y * high.y));
            corner = min(corner, min(by_x + by_y, next_x + next_y) - sideways * far);
        }
        const vec4 count = vec4(across[block.x], across[block.x + 1], across[block.x], across[block.x + 1]) *
                           vec4(down[block.y], down[block.y], down[block.y + 1], down[block.y + 1]);
        lit += dot(count, vec4(lessThan(here + forgives * corner, blocks[k])));
    }
    return lit;
}

// Where a point lies on the plan of map `i`, counted from the eye.
vec3 on_plan(int i, vec3 from_eye) { return vec3(dot(from_eye, sun_right[i].xyz), dot(from_eye, sun_up[i].xyz), dot(from_eye, sun_away[i].xyz)); }

// For a face of a block, which may meet any other in a corner: both sorts that stand upright on the plan. For a model: its own face.
vec2 steepness(int i, vec3 normal, bool of_model) {
    if (!of_model) {
        return vec2(sun_up[i].w, sun_away[i].w);
    }
    // To go one metre right on the plan, and neither up nor along the rays, is a step of cross(up, away) / whole in the world, and so
    // on. Such a step leaves the face, and going on along the ray leads back to it.
    const vec3 right = sun_right[i].xyz, up = sun_up[i].xyz, away = sun_away[i].xyz;
    const vec3 along = cross(right, up);
    const float whole = dot(along, away);
    // Where the light only grazes a face there is next to none of it, and nobody sees whether that is right.
    const float towards = max(-dot(normal, along) / whole, 0.02);
    return vec2(dot(normal, cross(up, away)), dot(normal, cross(away, right))) / whole / towards;
}

// How far out a point lies on map `i`, as a share of its radius.
float out_on(int i, vec3 here) { return max(max(abs(here.x), abs(here.y)), abs(here.z) / sun_reach.z) / sun_shift[i].w; }

float lit_by_land(int i, vec3 here, vec3 normal, vec3 next, bool of_model) {
    return lit_in_map(sun_maps, i, here + sun_shift[i].xyz, steepness(i, normal, of_model), steepness(i, next, of_model), of_model);
}

// `m`: which of the moving maps. Nearly everywhere nothing that moves is near, and nothing has to be looked up.
float lit_by_moving(int m, vec3 here, vec3 normal, vec3 next, bool of_model) {
    const vec4 area = moving_area[m];
    if (any(lessThan(here.xy, area.xy)) || any(greaterThan(here.xy, area.zw))) {
        return 1.0;
    }
    const int i = kLandMaps + m;
    return lit_in_map(moving_maps, i, here + sun_shift[i].xyz, steepness(i, normal, of_model), steepness(i, next, of_model), of_model);
}

// Both go from the finest map to the widest, take the first one that reaches the point, and let it fade into the next one near its rim.
// Further away than all maps reach nothing lies in a shadow.
float land_lets_through(vec3 from_eye, vec3 normal, vec3 next, bool of_model) {
    const int maps = int(sun_reach.w);
    for (int i = 0; i < maps; ++i) {
        const vec3 here = on_plan(i, from_eye);
        const float out_there = out_on(i, here);
        if (out_there < sun_reach.y) {
            const float lit = lit_by_land(i, here, normal, next, of_model), to_next = smoothstep(sun_reach.x, sun_reach.y, out_there);
            if (to_next == 0.0) {
                return lit;
            }
            return mix(lit, i + 1 < maps ? lit_by_land(i + 1, on_plan(i + 1, from_eye), normal, next, of_model) : 1.0, to_next);
        }
    }
    return 1.0;
}
float moving_lets_through(vec3 from_eye, vec3 normal, vec3 next, bool of_model) {
    const vec3 here = on_plan(kLandMaps, from_eye);  // all of them keep to the sun as it stands now
    for (int m = 0; m < kMovingMaps; ++m) {
        const float out_there = out_on(kLandMaps + m, here);
        if (out_there < sun_reach.y) {
            const float lit = lit_by_moving(m, here, normal, next, of_model), to_next = smoothstep(sun_reach.x, sun_reach.y, out_there);
            if (to_next == 0.0) {
                return lit;
            }
            return mix(lit, m + 1 < kMovingMaps ? lit_by_moving(m + 1, here, normal, next, of_model) : 1.0, to_next);
        }
    }
    return 1.0;
}

// `normal`: of the flat face itself. `round`: of what it only is a part of. The face bends to `round` here, and so about as far again to the next one.
float sun_arrives(vec3 from_eye, vec3 normal, vec3 round, bool of_model) {
    if (sun_reach.w == 0.0) {
        return 1.0;
    }
    const vec3 next = normalize(2.0 * round - normal);
    const float land = land_lets_through(from_eye, normal, next, of_model);
    return land == 0.0 ? 0.0 : min(land, moving_lets_through(from_eye, normal, next, of_model));
}

// How much of a lamp's light arrives. `way`: from the lamp to the point; `side`: where the flat face looks. `mark`: the lamp's sheet + 1, and
// after the point how near it begins, as a share of `reach`.
// A sheet has six fields, three in a row: what the lamp sees to the east, west, up, down, south and north. shadows.cpp draws them.
const float kFieldRim = 3.0;  // texels round each field that belong to its neighbours, so that a soft edge never has to look across

float lamp_arrives(vec3 way, vec3 side, float mark, float reach) {
    const float sheet = floor(mark) - 1.0, near = fract(mark) * reach, field = floor(float(textureSize(moving_maps, 0).x) / 3.0), wide = field / (field - 2.0 * kFieldRim);
    // A lit face must not throw a shadow onto itself. So the point is moved off it, by as much as a soft edge is wide there.
    const vec3 before = abs(way);
    const float texel = 2.0 * wide / field * max(max(before.x, before.y), before.z);
    const vec3 at = way - side * (sign(dot(way, side)) * 2.5 * texel), far = abs(at);
    const int axis = far.x >= far.y && far.x >= far.z ? 0 : far.y >= far.z ? 1 : 2;
    const float deep = far[axis];
    if (deep <= near) {
        return 1.0;
    }
    const vec2 on_field = vec2(axis == 0 ? at.z : at.x, axis == 1 ? at.z : at.y) / (deep * wide);
    const int number = 2 * axis + (at[axis] < 0.0 ? 1 : 0);
    const vec2 place = vec2(number % 3, number / 3) * field + (on_field * 0.5 + 0.5) * field - 0.5, first = floor(place), part = place - first;
    const vec4 across = weights(part.x), down = weights(part.y);
    const float here = reach / (reach - near) * (1.0 - near / deep) - 2.0 / 65535.0;  // but for the rounding of the numbers in the map
    float lit = 0.0;
    for (int k = 0; k < 4; ++k) {
        const ivec2 block = 2 * ivec2(k & 1, k >> 1);
        const vec4 found = textureGather(moving_maps, vec3((first + vec2(block)) / vec2(textureSize(moving_maps, 0).xy), sheet)).wzxy;
        const vec4 count = vec4(across[block.x], across[block.x + 1], across[block.x], across[block.x + 1]) * vec4(down[block.y], down[block.y], down[block.y + 1], down[block.y + 1]);
        lit += dot(count, vec4(lessThan(vec4(here), found)));
    }
    return lit;
}

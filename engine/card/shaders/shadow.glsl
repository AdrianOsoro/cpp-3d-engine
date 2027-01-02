// How much of the sun's light arrives at a point: 1 in the open, 0 in a shadow, something between at a shadow's edge.
//
// A shadow map is a floor plan of the land, see view/sun_view.hpp. Everything is slid along the sun's rays down to the ground, so
// all that lies on one ray comes to lie on one point of the plan (a texel). There it says how far along the ray the first
// thing is. Is our point further along than that? Then something stands between it and the sun.
#extension GL_EXT_control_flow_attributes : require  // [[dont_unroll]]: unrolled, the loops below would make the programs of the card twice as long, and all pixels slower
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
#ifdef SHADOW_BLOCKS_AT  // who does not say where this lies has only sharp edges
#include "grain.glsl"
layout(set = 2, binding = SHADOW_BLOCKS_AT) uniform sampler2DArray shadow_blocks;  // see shadow_blocks.frag: first those of the land, on the same sheets as its maps
const float kBlocksOfMoving = 5.0;  // and from this sheet on those of what moves
#endif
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
    vec4 sun_wide;        // x: how wide half the sun is, in radians; 0: a point, and all edges are equally sharp. y: another number above 0 in each picture, or 0 without smoothing over time
};

// The sun is no point but a disc, so the edge of a shadow is the wider the further away what throws it is. From a point of the land the disc is seen through
// a cone, and where the cone goes through the height of the thing it is on the plan an ellipse. Whatever lies in the ellipse of its own height
// hides some of the sun. Something close by has an ellipse smaller than the texels, so it is asked as if the sun were a point: see lit_in_map(). The
// rest is "far". Nearly everywhere a few looks at small plans of the maps say that there is nothing far about, or nothing else (anything_far()). Only at an edge
// it is looked for (far_round()), and then it is counted at how many of 16 points of the ellipse of its height it is there (hidden_by_far()).
//
// The points lie as the seeds of a sunflower do, and each glides from texel to texel. So they give no grain, and nothing crawls when the eye moves. Between them a
// grating may slip through: with smoothing over time they are turned for each pixel and each picture, and it mixes them.
struct Cone {
    vec2 slides;  // how far something slides on the plan for each metre along the rays
    float whole;  // 1 + the square of that
    float far;    // from so many metres on something is far: its ellipse is then a little wider than a texel
};
const float kSmallest = 1.2, kWidest = 10.0;  // half an ellipse, in texels: what is smaller is not far; what is wider is asked in the next map

// How far out a place on the plan lies, in the measure in which the ellipse of something `high` metres off reaches out to high * sun_wide.x.
vec4 out_in_cone(Cone cone, vec4 x, vec4 y) {
    const vec4 along = x * cone.slides.x + y * cone.slides.y;
    return sqrt(max((x * x + y * y - along * along / cone.whole) / cone.whole, 0.0));
}
// How much of a texel there lies in the ellipse of something `above` metres off.
vec4 in_ellipse(Cone cone, vec4 above, vec4 x, vec4 y, float metres) {
    return clamp((above * sun_wide.x - out_in_cone(cone, x, y)) * sqrt(cone.whole) / metres + 0.5, 0.0, 1.0);
}
Cone cone_of(int i, float metres) {
    Cone cone;
    cone.slides = vec2(dot(sun_right[i].xyz, sun_away[i].xyz), dot(sun_up[i].xyz, sun_away[i].xyz));
    cone.whole = 1.0 + dot(cone.slides, cone.slides);
    cone.far = kSmallest * metres / (sun_wide.x * cone.whole);
    return cone;
}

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
//
// Returns how much is lit, and of how much that can be said: what is far is left out. It goes to `far`, see far_round().
vec2 lit_in_map(sampler2DArray maps, int i, vec3 at, vec2 steep, vec2 next, bool one_face, Cone cone, inout vec2 far) {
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
    float lit = 0.0, known = 1.0;
    for (int k = 0; k < 4; ++k) {
        const ivec2 block = 2 * ivec2(k & 1, k >> 1);
        const vec2 low = (vec2(block) - 1.0 - part) * metres, high = low + metres;  // from the point to those texels
        const vec4 by_x = steep.x * vec4(low.x, high.x, low.x, high.x), by_y = steep.y * vec4(low.y, low.y, high.y, high.y);
        vec4 corner = min(vec4(0.0), one_face ? by_x + by_y : min(by_x, by_y));
        if (sideways > 0.0) {
            const vec4 next_x = next.x * vec4(low.x, high.x, low.x, high.x), next_y = next.y * vec4(low.y, low.y, high.y, high.y);
            const vec4 off = sqrt(vec4(low.x * low.x, high.x * high.x, low.x * low.x, high.x * high.x) + vec4(low.y * low.y, low.y * low.y, high.y * high.y, high.y * high.y));
            corner = min(corner, min(by_x + by_y, next_x + next_y) - sideways * off);
        }
        const vec4 count = vec4(across[block.x], across[block.x + 1], across[block.x], across[block.x + 1]) *
                           vec4(down[block.y], down[block.y], down[block.y + 1], down[block.y + 1]);
        lit += dot(count, vec4(lessThan(here + forgives * corner, blocks[k])));
        const vec4 above = here + corner - blocks[k], is_far = vec4(greaterThan(above, vec4(cone.far)));
        if (is_far != vec4(0.0)) {
            known -= dot(count, is_far);
            const vec4 counts = is_far * in_ellipse(cone, above, vec4(low.x, high.x, low.x, high.x), vec4(low.y, low.y, high.y, high.y), metres);
            far += vec2(dot(counts, above), dot(counts, vec4(1.0)));
        }
    }
    return vec2(lit, known);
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

float texel_of(sampler2DArray maps, int i) { return 2.0 * sun_shift[i].w / float(textureSize(maps, 0).x); }

// Two by two texels of a wider map, from the point: where they lie on the plan, and how far before the point along the rays something is there. A lit
// face is nearer to the sun to one side of the point, which is no shadow either.
struct Four {
    vec4 x, y, above;
};
Four four_round(sampler2DArray maps, int i, vec2 corner, vec2 place, float here, vec2 steep, bool one_face, float metres) {
    const float deep = sun_shift[i].w * sun_reach.z;
    const vec2 low = (corner - place) * metres, high = low + metres;
    Four four;
    four.x = vec4(low.x, high.x, low.x, high.x), four.y = vec4(low.y, low.y, high.y, high.y);
    const vec4 by_x = steep.x * four.x, by_y = steep.y * four.y;
    const vec4 depth = (textureGather(maps, vec3((corner + 1.0) / float(textureSize(maps, 0).x), sun_right[i].w)).wzxy * 2.0 - 1.0) * deep;
    four.above = here - 2.0 * deep / 65535.0 + min(vec4(0.0), one_face ? by_x + by_y : min(by_x, by_y)) - depth;
    return four;
}

// The seeds of a sunflower: each lies a little further round than the one before, and so much further out that all have as much room. The first way is
// vec2(cos(turned), sin(turned)).
const mat2 kFurther = mat2(-0.73736888, 0.67549029, -0.67549029, -0.73736888);  // by 2.39996323
float out_to(int k, int all) { return sqrt((float(k) + 0.5) / float(all)); }


#ifdef SHADOW_BLOCKS_AT
// Four blocks round the point, half a block or more to each side: how far before the point the nearest thing in them is, and the farthest one.
float block_of(sampler2DArray maps) { return float(textureSize(maps, 0).x / textureSize(shadow_blocks, 0).x); }  // texels
vec2 before_in_blocks(sampler2DArray maps, int i, vec3 at) {
    const float deep = sun_shift[i].w * sun_reach.z;
    const vec3 where = vec3(at.xy / sun_shift[i].w * 0.5 + 0.5, i < kLandMaps ? sun_right[i].w : sun_right[i].w + kBlocksOfMoving);
    const vec4 nearest = textureGather(shadow_blocks, where), farthest = textureGather(shadow_blocks, where, 1);
    return at.z - 2.0 * deep / 65535.0 - (vec2(min(min(nearest.x, nearest.y), min(nearest.z, nearest.w)), max(max(farthest.x, farthest.y), max(farthest.z, farthest.w))) * 2.0 - 1.0) * deep;
}

// Looks for what is far round the point, at 4 times `looks` texels no further off than `wide` texels. Adds to `far`: the sum of how far, and how many.
void far_round(sampler2DArray maps, int i, vec3 at, vec2 steep, bool one_face, Cone cone, int looks, float wide, vec2 first_way, inout vec2 far) {
    const float metres = texel_of(maps, i);
    const vec2 place = (at.xy / sun_shift[i].w * 0.5 + 0.5) * float(textureSize(maps, 0).x) - 0.5;
    vec2 way = first_way;
    [[dont_unroll]] for (int k = 0; k < looks; ++k, way = kFurther * way) {
        const Four four = four_round(maps, i, floor(place + way * (out_to(k, looks) * wide)), place, at.z, steep, one_face, metres);
        const vec4 counts = vec4(greaterThan(four.above, vec4(cone.far))) * in_ellipse(cone, four.above, four.x, four.y, metres);
        far += vec2(dot(counts, four.above), dot(counts, vec4(1.0)));
    }
}

// How much of the ellipse of what is `high` metres off is hidden by what is far. Then what the rest says of what is close by: how much of it is
// lit, and how much rest there is.
vec3 hidden_by_far(sampler2DArray maps, int i, vec3 at, vec2 steep, bool one_face, Cone cone, float high, vec2 first_way) {
    const int kLooks = 16;
    const float metres = texel_of(maps, i), slid = length(cone.slides), across = high * sun_wide.x * sqrt(cone.whole) / metres;
    const vec2 along = slid > 1e-4 ? cone.slides / slid : vec2(1.0, 0.0);
    const mat2 to_ellipse = mat2(along * (across * sqrt(cone.whole)), vec2(-along.y, along.x) * across);
    const vec2 place = (at.xy / sun_shift[i].w * 0.5 + 0.5) * float(textureSize(maps, 0).x) - 0.5;
    vec3 sum = vec3(0.0);
    vec2 way = first_way;
    [[dont_unroll]] for (int k = 0; k < kLooks; ++k, way = kFurther * way) {
        const vec2 there = place + to_ellipse * (way * out_to(k, kLooks)), corner = floor(there), part = there - corner;
        const Four four = four_round(maps, i, corner, place, at.z, steep, one_face, metres);
        const vec4 counts = vec4((1.0 - part.x) * (1.0 - part.y), part.x * (1.0 - part.y), (1.0 - part.x) * part.y, part.x * part.y), is_far = vec4(greaterThan(four.above, vec4(cone.far)));
        sum += vec3(dot(counts, is_far), dot(counts, vec4(lessThan(four.above, vec4(metres)))), dot(counts, 1.0 - is_far));
    }
    return sum / float(kLooks);
}

#endif

#ifdef SHADOW_BLOCKS_AT
// Whether something is about that is far: a bit for each map, from `i` on, in whose blocks it is. kOpen: nothing at all is nearer to the sun there, not even something
// low. kCovered: everything there is far before the point.
//
// What is so high that half a block of one map does not reach to the rim of its ellipse is asked of the next map. So each has to answer only for some heights, and
// the face on which the point lies, which is higher to one side, does not count as something high.
const int kOpen = -1, kCovered = -2;
int anything_far(sampler2DArray maps, int i, int last, vec3 from_eye, Cone cone) {
    const float block = block_of(maps);
    float from = cone.far;
    int about = 0;
    bool open = false;
    vec2 before = vec2(0.0);
    [[dont_unroll]] for (int k = 0; i + k <= last; ++k) {
        const vec2 found = before_in_blocks(maps, i + k, on_plan(i + k, from_eye) + sun_shift[i + k].xyz);
        open = open || (k == 0 && found.x < 0.0);
        if (found.x > from) {
            about |= 1 << k;
            before = found;
        }
        from = max(from, 0.5 * block * texel_of(maps, i + k) / (sun_wide.x * cone.whole));
    }
    return before.y > cone.far ? kCovered : about == 0 && open ? kOpen : about;
}

// How much of the sun's disc is seen past what is far and what is close by. `close`: what lit_in_map() says, and `far` too.
float lit_by_disc(sampler2DArray maps, int i, int last, vec3 from_eye, vec2 steep, bool of_model, Cone cone, int about, vec2 close, vec2 far) {
    const float turned = sun_wide.y > 0.0 ? 6.2831853 * fract(grain(gl_FragCoord.xy) + sun_wide.y) : 0.0;
    const vec2 first_way = vec2(cos(turned), sin(turned));
    [[dont_unroll]] for (int k = 0; i + k <= last; ++k) {
        if ((about >> k & 1) != 0) {
            const bool wider = k == 0 && i < last;  // what is only just far is found in the 4 x 4 texels of the next map round the point
            const int j = wider ? i + 1 : i + k;
            far_round(maps, j, on_plan(j, from_eye) + sun_shift[j].xyz, steep, of_model, cone, wider ? 4 : 8, wider ? 2.0 : 8.0, first_way, far);
        }
    }
    if (far.y == 0.0) {
        return close.x / max(close.y, 1e-4);
    }
    const float high = far.x / far.y, half_wide = high * sun_wide.x * cone.whole;
    int best = i;
    while (best < last && half_wide > kWidest * texel_of(maps, best)) {
        ++best;
    }
    // Near the end of what one map is good for, it fades into the next.
    const float to_wider = best < last ? smoothstep(0.8 * kWidest, kWidest, half_wide / texel_of(maps, best)) : 0.0;
    vec3 hidden = vec3(0.0);
    [[dont_unroll]] for (int k = 0; k < (to_wider > 0.0 ? 2 : 1); ++k) {
        hidden += (k == 0 ? 1.0 - to_wider : to_wider) * hidden_by_far(maps, best + k, on_plan(best + k, from_eye) + sun_shift[best + k].xyz, steep, of_model, cone, high, first_way);
    }
    // Under something far a map does not show what is close by. There it is taken to be as it is beside it, or the sun would shine into a house at the
    // edge of a tower's shadow. What lies nearest to the point counts most.
    const vec2 rest = close + 0.02 * hidden.yz;
    return (1.0 - hidden.x) * (rest.y > 1e-5 ? min(rest.x / rest.y, 1.0) : 1.0);
}
#endif

// How much of the sun map `i` lets through, and the wider ones after it up to `last`, which are asked about what is far.
float lit_through(sampler2DArray maps, int i, int last, vec3 from_eye, vec3 normal, vec3 next, bool of_model) {
    const vec2 steep = steepness(i, normal, of_model);
    Cone cone = Cone(vec2(0.0), 1.0, 1e9);  // nothing is far
#ifdef SHADOW_BLOCKS_AT
    int about = 0;
    if (sun_wide.x > 0.0) {
        cone = cone_of(i, texel_of(maps, i));
        about = anything_far(maps, i, last, from_eye, cone);
        if (about < 0) {
            return about == kOpen ? 1.0 : 0.0;
        }
    }
#endif
    vec2 far = vec2(0.0);
    const vec2 close = lit_in_map(maps, i, on_plan(i, from_eye) + sun_shift[i].xyz, steep, steepness(i, next, of_model), of_model, cone, far);
#ifdef SHADOW_BLOCKS_AT
    if (about != 0) {
        return lit_by_disc(maps, i, last, from_eye, steep, of_model, cone, about, close, far);
    }
#endif
    return close.x;
}

// `m`: which of the moving maps. Nearly everywhere nothing that moves is near, and nothing has to be looked up.
bool may_be_moving(int m, vec3 here) { return all(greaterThanEqual(here.xy, moving_area[m].xy)) && all(lessThanEqual(here.xy, moving_area[m].zw)); }

// Both go from the finest map to the widest, take the first one that reaches the point, and let it fade into the next one near its rim.
// Further away than all maps reach nothing lies in a shadow. They ask in a loop and not in two places, for the card's programs would double with it.
float land_lets_through(vec3 from_eye, vec3 normal, vec3 next, bool of_model) {
    const int last = int(sun_reach.w) - 1;
    float lit = 0.0, left = 1.0;  // `left`: how much is still to be said
    [[dont_unroll]] for (int i = 0; i <= last && left > 0.0; ++i) {
        const float out_there = out_on(i, on_plan(i, from_eye));
        if (out_there < sun_reach.y || left < 1.0) {
            const float to_next = left < 1.0 ? 0.0 : smoothstep(sun_reach.x, sun_reach.y, out_there);
            lit += (left - to_next) * lit_through(sun_maps, i, last, from_eye, normal, next, of_model);
            left = to_next;
        }
    }
    return lit + left;
}
float moving_lets_through(vec3 from_eye, vec3 normal, vec3 next, bool of_model) {
    const vec3 here = on_plan(kLandMaps, from_eye);  // all of them keep to the sun as it stands now
    float lit = 0.0, left = 1.0;
    [[dont_unroll]] for (int m = 0; m < kMovingMaps && left > 0.0; ++m) {
        const float out_there = out_on(kLandMaps + m, here);
        if (out_there < sun_reach.y || left < 1.0) {
            const float to_next = left < 1.0 ? 0.0 : smoothstep(sun_reach.x, sun_reach.y, out_there);
            lit += (left - to_next) * (may_be_moving(m, here) ? lit_through(moving_maps, kLandMaps + m, kLandMaps + kMovingMaps - 1, from_eye, normal, next, of_model) : 1.0);
            left = to_next;
        }
    }
    return lit + left;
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

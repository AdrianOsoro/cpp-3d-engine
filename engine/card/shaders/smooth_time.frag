#version 450
// Smooth edges out of many pictures: each is drawn with one sample for each pixel and shifted by another part of a pixel, and this mixes
// the new one into what the ones before have given. The land stands still, so the depth of a pixel and the two cameras say where it was in
// the picture before. The sky has no depth: only where the eye looks counts there. (Clouds stand still too. Once they drift, the old
// direction of a cloud has to come from its wind.) What moves by itself says where it was: moved.glsl.
#extension GL_GOOGLE_include_directive : require

layout(set = 2, binding = 0) uniform sampler2D light;   // the new picture
layout(set = 2, binding = 1) uniform sampler2D depth;   // of the new picture: nearest / metres, 0 for the sky
layout(set = 2, binding = 2) uniform sampler2D before;  // what this kept last time: calmed colours. a: 1 / metres, or - that for a thing
layout(set = 2, binding = 3) uniform sampler2D moved_by;  // see moved.glsl; w is 0 for the land

layout(std140, set = 3, binding = 0) uniform Cameras {
    vec4 right, up, forward;              // as in Frame
    vec4 old_right, old_up, old_forward;  // of the picture before
    vec4 moved;                           // xyz: from the old eye to the new one; w: 1 if there is a picture before
    vec4 size;                            // xy: of both pictures; zw: by how many pixels the new one was shifted, to the right and down
    vec4 settle;                          // while nothing changes. x: 1, so what was seen before is true; y: how much a picture counts, or 0 for the usual
};

layout(location = 0) in vec2 at;
layout(location = 0) out vec4 colour;  // light again
layout(location = 1) out vec4 kept;    // for the next picture

// How much a new picture counts. While all stands still a small part does not flicker; while something moves over the screen the old
// colours get softer with each picture, so there the new one counts more.
const float kStill = 0.1, kMoving = 0.4, kMoves = 0.5;  // from kMoves pixels in a picture on it is moving
const float kSpread = 1.25;  // how far old colours may lie outside of what is usual round the pixel
const float kEven = 0.02, kUneven = 0.05;  // how far the brightness of nine pixels spreads where there is only a slope of light, and where there is an edge
const float kNarrow = 8.0;   // how fast a drawn pixel counts less, the farther it lies from the place asked for

// Bright lights count less, or a single one would sparkle whenever a picture happens to hit it. The way back is exact.
vec3 calm(vec3 c) { return c / (1.0 + max(c.r, max(c.g, c.b))); }
vec3 wild(vec3 c) { return c / max(1.0 - max(c.r, max(c.g, c.b)), 1e-4); }
// Brightness and two colours: old colours are cut off along these, which shows least.
vec3 to_parts(vec3 c) { return vec3(dot(c, vec3(0.25, 0.5, 0.25)), 0.5 * (c.r - c.b), dot(c, vec3(-0.25, 0.5, -0.25))); }
vec3 from_parts(vec3 p) { return vec3(p.x + p.y - p.z, p.x + p.z, p.x - p.y - p.z); }

// The picture before between its pixels, with a curve sharper than the usual one: while the eye moves each picture is taken from
// the one before, and what a softer curve loses each time adds up. The outermost corners matter so little that five looks do for
// sixteen, but only since the colours were kept calmed: the card mixes them before they can be calmed here.
vec3 old_colour(vec2 where) {
    const float kSharp = 0.8;  // 0.5 is the usual curve
    const vec2 pixel = where * size.xy, middle = floor(pixel - 0.5) + 0.5, f = pixel - middle;
    const vec2 w0 = kSharp * f * (-1.0 + f * (2.0 - f)), w1 = 1.0 + f * f * (kSharp - 3.0 + (2.0 - kSharp) * f), w2 = f * (kSharp + f * (3.0 - 2.0 * kSharp + (kSharp - 2.0) * f)),
               w3 = kSharp * f * f * (f - 1.0);
    const vec2 w12 = w1 + w2, p0 = (middle - 1.0) / size.xy, p12 = (middle + w2 / w12) / size.xy, p3 = (middle + 2.0) / size.xy;
    const vec3 sum = texture(before, vec2(p12.x, p0.y)).rgb * (w12.x * w0.y) + texture(before, vec2(p0.x, p12.y)).rgb * (w0.x * w12.y) + texture(before, p12).rgb * (w12.x * w12.y) +
                     texture(before, vec2(p3.x, p12.y)).rgb * (w3.x * w12.y) + texture(before, vec2(p12.x, p3.y)).rgb * (w12.x * w3.y);
    return max(sum / (w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y), 0.0);
}

// The calmed colour of this place, and 1 / metres, or - that for a thing.
vec4 mixed() {
    const vec2 here = gl_FragCoord.xy;
    const ivec2 middle = ivec2(floor(here + size.zw)), last = ivec2(size.xy) - 1;
    vec3 sum = vec3(0.0), mean = vec3(0.0), square = vec3(0.0), least = vec3(1e9), most = vec3(-1e9);
    float weights = 0.0, nearest = -1.0, farthest = 1e9;
    vec2 nearest_at = here;
    ivec2 nearest_pixel = middle;
    bool things = false, land = false;  // whether there are any of these among the nine
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            const ivec2 p = clamp(middle + ivec2(x, y), ivec2(0), last);
            const vec2 shows = vec2(p) + 0.5 - size.zw, away = shows - here;  // the place that this pixel was drawn for
            const vec3 c = to_parts(calm(texelFetch(light, p, 0).rgb));
            const float weight = exp(-kNarrow * dot(away, away));
            sum += c * weight;
            weights += weight;
            mean += c;
            square += c * c;
            least = min(least, c);
            most = max(most, c);
            const float close = texelFetch(depth, p, 0).r / forward.w;
            farthest = min(farthest, close);
            if (close > nearest) {
                nearest = close;
                nearest_at = shows;
                nearest_pixel = p;
            }
            const bool is_thing = texelFetch(moved_by, p, 0).w > 0.0;
            things = things || is_thing;
            land = land || !is_thing;
        }
    }
    const ivec2 own = clamp(middle, ivec2(0), last);
    const float close = texelFetch(depth, own, 0).r / forward.w * (texelFetch(moved_by, own, 0).w > 0.0 ? -1.0 : 1.0);
    const vec3 fresh = sum / weights;
    const vec4 alone = vec4(clamp(from_parts(fresh), 0.0, 0.9999), close);
    if (moved.w == 0.0) {
        return alone;
    }
    // The edge of a near thing moves with that thing, so the nearest of the nine says where all of them were.
    const vec4 of_thing = texelFetch(moved_by, nearest_pixel, 0);
    vec2 way;                // in pixels, to where it was
    float then_close = 0.0;  // 1 / metres then
    if (of_thing.w > 1.5) {
        return alone;
    } else if (of_thing.w > 0.0) {
        way = of_thing.xy * size.xy;
        then_close = of_thing.z;
    } else {
        const vec2 on_screen = nearest_at / size.xy * vec2(2.0, -2.0) + vec2(-1.0, 1.0);
        const vec3 ray = forward.xyz + right.xyz * (on_screen.x * right.w) + up.xyz * (on_screen.y * up.w);
        const vec3 then = nearest > 0.0 ? ray / nearest + moved.xyz : ray;
        const float ahead = dot(then, old_forward.xyz);
        if (ahead < old_forward.w && nearest > 0.0 || ahead <= 0.0) {
            return alone;
        }
        way = (vec2(dot(then, old_right.xyz) / old_right.w, dot(then, old_up.xyz) / old_up.w) / ahead * vec2(0.5, -0.5) + 0.5) * size.xy - nearest_at;
        then_close = nearest > 0.0 ? 1.0 / ahead : 0.0;
    }
    const vec2 old_place = (here + way) / size.xy;
    if (any(lessThan(old_place, vec2(0.0))) || any(greaterThan(old_place, vec2(1.0)))) {
        return alone;
    }
    vec3 old = to_parts(old_colour(old_place));
    if (settle.x == 0.0) {
        // Something was in front that is gone, or something is in front that was not there: the old colour belongs to another thing. Or it
        // was a thing where there is only land now, however near they are to each other, or the other way round.
        const float change = nearest > 0.0 ? then_close / nearest : 1.0;
        const float kept_close = texelFetch(before, min(ivec2(old_place * size.xy), last), 0).a, old_close = abs(kept_close);
        if (old_close > nearest * change * 1.1 + 1e-5 || old_close < farthest * change * 0.9 - 1e-5 || !(kept_close < 0.0 ? things : land)) {
            return alone;
        }
    }
    if (settle.y > 0.0) {
        return vec4(clamp(from_parts(mix(old, fresh, settle.y)), 0.0, 0.9999), close);
    }
    mean /= 9.0;
    // A thing that turns: the old colour is that of the right spot, but in the light it had then. So what lies around it says by how much
    // the light has changed. Only inside of the thing and where it has no edges: there the nine say more about how the pixels happened to fall.
    const float speed = min(length(way) / kMoves, 1.0), even = 1.0 - smoothstep(kEven, kUneven, sqrt(max(square.x / 9.0 - mean.x * mean.x, 0.0)));
    if (things && !land && speed * even > 0.0) {
        const vec2 then = vec2(own) + 0.5 - size.zw + way;  // the middle of the nine, not `here`: else a slope of light would count as a change
        vec3 old_mean = vec3(0.0);
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                old_mean += to_parts(texture(before, (then + vec2(x, y)) / size.xy).rgb);
            }
        }
        old += (mean - old_mean / 9.0) * (speed * even);
    }
    const vec3 spread = sqrt(max(square / 9.0 - mean * mean, 0.0)) * kSpread;
    const vec3 low = max(least, mean - spread), high = min(most, mean + spread), half_box = 0.5 * (high - low) + 1e-4, centre = 0.5 * (high + low);
    const vec3 off = old - centre, over = abs(off / half_box);
    old = centre + off / max(1.0, max(over.x, max(over.y, over.z)));
    return vec4(clamp(from_parts(mix(old, fresh, mix(kStill, kMoving, speed))), 0.0, 0.9999), close);
}

void main() {
    kept = mixed();
    colour = vec4(wild(kept.rgb), 1.0);
}

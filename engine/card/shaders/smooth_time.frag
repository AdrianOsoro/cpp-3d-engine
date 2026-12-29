#version 450
// Smooth edges, and more pixels than were drawn, out of many pictures: each is drawn shifted by another part of a pixel, and this
// mixes the new one into what the ones before have given. The land stands still, so the depth of a pixel and the two cameras say
// where it was in the picture before.
#extension GL_GOOGLE_include_directive : require

layout(set = 2, binding = 0) uniform sampler2D light;   // the new picture. a: how far the old one may count at this place
layout(set = 2, binding = 1) uniform sampler2D depth;   // of the new picture: nearest / metres, 0 for the sky
layout(set = 2, binding = 2) uniform sampler2D before;  // what this gave last time. a: 1 / metres

layout(std140, set = 3, binding = 0) uniform Cameras {
    vec4 right, up, forward;              // as in Frame
    vec4 old_right, old_up, old_forward;  // of the picture before
    vec4 moved;                           // xyz: from the old eye to the new one; w: 1 if there is a picture before
    vec4 sizes;                           // xy: pixels of the new picture; zw: of the finished one
    vec4 shift;                           // xy: by how many of its pixels the new picture was shifted, to the right and down
    vec4 knobs, more;  // TRIAL: mode, curve, whose motion, spread; new share, thrown away: middle, clip off, -
};

layout(location = 0) in vec2 at;
layout(location = 0) out vec4 colour;

// Bright lights count less, or a single one would sparkle whenever a picture happens to hit it. The way back is exact.
vec3 calm(vec3 c) { return c / (1.0 + max(c.r, max(c.g, c.b))); }
vec3 wild(vec3 c) { return c / max(1.0 - max(c.r, max(c.g, c.b)), 1e-4); }
// Brightness and two colours: old colours are cut off along these, which shows least.
vec3 to_parts(vec3 c) { return vec3(dot(c, vec3(0.25, 0.5, 0.25)), 0.5 * (c.r - c.b), dot(c, vec3(-0.25, 0.5, -0.25))); }
vec3 from_parts(vec3 p) { return vec3(p.x + p.y - p.z, p.x + p.z, p.x - p.y - p.z); }

// The picture before between its pixels, with a curve that keeps it sharp: mixing the nearest four each time would blur it more
// and more. The outermost corners matter so little that five looks do for sixteen.
vec3 old_colour(vec2 where) {
    const vec2 size = sizes.zw, pixel = where * size, middle = floor(pixel - 0.5) + 0.5, f = pixel - middle;
    const float A = more.w > 0.0 ? more.w : 0.5;
    const vec2 w0 = A * f * (-1.0 + f * (2.0 - f)), w1 = 1.0 + f * f * (A - 3.0 + (2.0 - A) * f), w2 = f * (A + f * (3.0 - 2.0 * A + (A - 2.0) * f)), w3 = A * f * f * (f - 1.0);
    if (more.y >= 3.0) {
        const vec2 w[4] = vec2[4](w0, w1, w2, w3);
        vec3 all = vec3(0.0);
        float parts = 0.0;
        for (int y = 0; y < 4; ++y) {
            for (int x = 0; x < 4; ++x) {
                if (more.y == 4.0 && (x == 0 || x == 3) && (y == 0 || y == 3)) { continue; }  // what five looks at calmed pixels would give
                parts += w[x].x * w[y].y;
                all += calm(texelFetch(before, clamp(ivec2(middle) + ivec2(x - 1, y - 1), ivec2(0), ivec2(size) - 1), 0).rgb) * (w[x].x * w[y].y);
            }
        }
        return max(all / parts, 0.0);
    }
    const vec2 w12 = w1 + w2, p0 = (middle - 1.0) / size, p12 = (middle + w2 / w12) / size, p3 = (middle + 2.0) / size;
    const vec3 sum = calm(texture(before, vec2(p12.x, p0.y)).rgb) * (w12.x * w0.y) + calm(texture(before, vec2(p0.x, p12.y)).rgb) * (w0.x * w12.y) +
                     calm(texture(before, p12).rgb) * (w12.x * w12.y) + calm(texture(before, vec2(p3.x, p12.y)).rgb) * (w3.x * w12.y) +
                     calm(texture(before, vec2(p12.x, p3.y)).rgb) * (w12.x * w3.y);
    return max(sum / (w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y), 0.0);
}

void main() {
    const vec2 place = gl_FragCoord.xy / sizes.zw, here = place * sizes.xy;
    const ivec2 middle = ivec2(floor(here + shift.xy)), last = ivec2(sizes.xy) - 1;
    vec3 sum = vec3(0.0), mean = vec3(0.0), square = vec3(0.0), least = vec3(1e9), most = vec3(-1e9);
    float weights = 0.0, nearest = -1.0, farthest = 1e9;
    vec2 nearest_at = here;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            const ivec2 p = clamp(middle + ivec2(x, y), ivec2(0), last);
            const vec2 shows = vec2(p) + 0.5 - shift.xy, away = shows - here;  // the place that this pixel was drawn for
            const vec3 c = to_parts(calm(texelFetch(light, p, 0).rgb));
            const float weight = exp(-knobs.y * dot(away, away));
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
            }
        }
    }
    const ivec2 own = clamp(middle, ivec2(0), last);
    const float close = texelFetch(depth, own, 0).r / forward.w;
    const vec3 fresh = sum / weights;
    colour = vec4(more.y == 1.0 ? texelFetch(light, own, 0).rgb : wild(from_parts(fresh)), close);
    if (knobs.x > 0.0) { colour.rgb = vec3(1.0, 0.0, 0.0); }
    if (false) {
        nearest = close;
        nearest_at = vec2(own) + 0.5 - shift.xy;
    }
    if (moved.w == 0.0) {
        return;
    }
    if (more.y >= 2.0) { nearest_at = here; }
    // The edge of a near thing moves with that thing, so the nearest of the nine says where all of them were.
    const vec2 on_screen = nearest_at / sizes.xy * vec2(2.0, -2.0) + vec2(-1.0, 1.0);
    const vec3 ray = forward.xyz + right.xyz * (on_screen.x * right.w) + up.xyz * (on_screen.y * up.w);
    const vec3 then = nearest > 0.0 ? ray / nearest + moved.xyz : ray;
    const float ahead = dot(then, old_forward.xyz);
    if (ahead < old_forward.w && nearest > 0.0 || ahead <= 0.0) {
        return;
    }
    const vec2 was = vec2(dot(then, old_right.xyz) / old_right.w, dot(then, old_up.xyz) / old_up.w) / ahead * vec2(0.5, -0.5) + 0.5;
    const vec2 old_place = place + was - nearest_at / sizes.xy;
    if (any(lessThan(old_place, vec2(0.0))) || any(greaterThan(old_place, vec2(1.0)))) {
        return;
    }
    // Something was in front that is gone, or something is in front that was not there: the old colour belongs to another thing.
    const float change = nearest > 0.0 ? 1.0 / (ahead * nearest) : 1.0;
    const float old_close = texelFetch(before, ivec2(old_place * sizes.zw), 0).a;
    if (old_close > nearest * change * 1.1 + 1e-5 || old_close < farthest * change * 0.9 - 1e-5) {
        return;
    }
    mean /= 9.0;
    const vec3 spread = sqrt(max(square / 9.0 - mean * mean, 0.0)) * knobs.w;
    const vec3 low = max(least, mean - spread), high = min(most, mean + spread), half_box = 0.5 * (high - low) + 1e-4, centre = 0.5 * (high + low);
    const vec3 off = to_parts(old_colour(old_place)) - centre, over = abs(off / half_box);
    const vec3 old = centre + off / (more.z > 0.0 ? 1.0 : max(1.0, max(over.x, max(over.y, over.z))));
    // With fewer pixels than the finished picture has, a new one counts only as far as it was drawn for this very place.
    const vec2 away = vec2(own) + 0.5 - shift.xy - here;
    const float speed = length((old_place - place) * sizes.zw), share = max(more.x, knobs.z * min(speed / 0.5, 1.0));
    const float part = mix(1.0, share * mix(1.0, exp(-knobs.y * dot(away, away)), sizes.x < sizes.z ? 1.0 : 0.0), texelFetch(light, own, 0).a);
    colour.rgb = wild(clamp(from_parts(mix(old, fresh, part)), 0.0, 0.9999));
    if (knobs.x > 0.0) { colour.rgb = vec3(0.0, max(over.x, max(over.y, over.z)) > 1.0 ? 1.0 : 0.0, 0.0); }
}

#version 450
// How much of what is around a point is not hidden by things near it, 1 in the open, out of the depths of the picture alone: along a few
// lines through each second pixel it looks how high the things on both sides stand before the sky. The method is GTAO, from the same paper as in
// thrown_back.glsl; the sums for one line are written as in Intel's XeGTAO. What the picture does not show hides nothing.
layout(std140, set = 3, binding = 0) uniform Looks {
    vec4 half_size;  // xy: half the picture's width and height one metre before the eye; z: nearest; w: how many metres around count
    vec4 size;       // xy: pixels; zw: by how many the picture is shifted, to the right and down
    vec4 turn;       // x: another number from 0 to 1 for each picture
};
layout(set = 2, binding = 0) uniform sampler2D half_wide;  // nearest / metres, 0 for the sky, half as wide as the scene: depth_down.frag
layout(set = 2, binding = 1) uniform sampler2D quarter;
layout(set = 2, binding = 2) uniform sampler2D eighth;
layout(set = 2, binding = 3) uniform sampler2D sixteenth;
layout(location = 0) in vec2 at;
layout(location = 0) out float open;

const float kPi = 3.14159265;
const int kLines = 2, kSteps = 7;  // each to both sides
const float kFades = 0.6;          // the last part of the way counts less and less
const float kFlat = 0.02;          // the sine of an angle: what rises less over the face hides nothing

// What lies in a square of 2^level pixels round this one, from the eye: to the right, up, ahead. A look that goes far takes a smaller
// picture: pixels that are far apart there still lie together in the card's memory, and it would else spend its time waiting for them.
// Beyond the edge it is what is at the edge, at its own place.
vec3 place(vec2 pixel, int level) {
    const ivec2 wide = max(ivec2(size.xy) >> level, ivec2(1)), there = clamp(ivec2(floor(pixel)) >> level, ivec2(0), wide - 1);
    const float near = level == 1 ? texelFetch(half_wide, there, 0).r : level == 2 ? texelFetch(quarter, there, 0).r : level == 3 ? texelFetch(eighth, there, 0).r : texelFetch(sixteenth, there, 0).r;
    const float ahead = half_size.z / max(near, 1e-7);
    const vec2 on_screen = ((vec2(there) + 0.5) * float(1 << level) - size.zw) / size.xy * vec2(2.0, -2.0) + vec2(-1.0, 1.0);
    return vec3(on_screen * half_size.xy, 1.0) * ahead;
}
// Of two neighbours the one that lies nearer in depth belongs to the same face. At the edge of the picture there is only one.
vec3 slope(vec2 pixel, vec2 step, vec3 here) {
    const vec3 before = here - place(pixel - step, 1), after = place(pixel + step, 1) - here;
    const bool first = any(lessThan(pixel - step, vec2(0.0))), final = any(greaterThanEqual(pixel + step, size.xy));
    return first || !final && abs(after.z) < abs(before.z) ? after : before;
}

// The light that comes in between the two horizons, x on the one side and y on the other, as cosines from the way to the eye.
float between(vec2 horizons, float n, float cosine) {
    const float h0 = -acos(clamp(horizons.y, -1.0, 1.0)), h1 = acos(clamp(horizons.x, -1.0, 1.0));
    return (cosine + 2.0 * h0 * sin(n) - cos(2.0 * h0 - n)) + (cosine + 2.0 * h1 * sin(n) - cos(2.0 * h1 - n));
}

float grain(vec2 pixel) { return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715)))); }

void main() {
    const vec2 pixel = floor(gl_FragCoord.xy) * 2.0 + 1.0;  // the middle of four pixels of the scene
    open = 1.0;
    if (texelFetch(half_wide, ivec2(gl_FragCoord.xy), 0).r <= 0.0) {
        return;
    }
    vec3 here = place(pixel, 1);
    const float reach = min(half_size.w / (here.z * half_size.y) * size.y * 0.5, size.y * 0.5);  // in pixels
    if (reach < 4.0) {
        return;
    }
    const float metres = reach * here.z * half_size.y / (size.y * 0.5);  // less than wanted where the eye is very near
    const vec3 to_eye = normalize(-here);
    vec3 normal = normalize(cross(slope(pixel, vec2(2.0, 0.0), here), slope(pixel, vec2(0.0, 2.0), here)));
    normal *= dot(normal, to_eye) < 0.0 ? -1.0 : 1.0;
    here *= 0.9992;  // or a flat floor would hide itself, by the last digits of its depth
    const float turned = fract(grain(gl_FragCoord.xy) + turn.x), along = fract(grain(gl_FragCoord.yx + 17.0) + turn.x * 1.618034);
    float sum = 0.0, whole = 0.0;
    for (int i = 0; i < kLines; ++i) {
        const float angle = (float(i) + turned) * kPi / float(kLines);
        const vec2 way = vec2(cos(angle), sin(angle));
        const vec3 flat_way = vec3(way, 0.0), across = flat_way - dot(flat_way, to_eye) * to_eye, axis = normalize(cross(across, to_eye));
        const vec3 in_plane = normal - axis * dot(normal, axis);
        const float length_in = max(length(in_plane), 1e-4);
        const float cosine = clamp(dot(in_plane, to_eye) / length_in, 0.0, 1.0), n = sign(dot(across, in_plane)) * acos(cosine);
        // Without anything near, the horizon is where the face itself ends.
        const vec2 low = vec2(cos(n + kPi * 0.5), cos(n - kPi * 0.5));
        vec2 high = low;
        for (int k = 0; k < kSteps; ++k) {
            const float part = (float(k) + along) / float(kSteps), far = max(part * sqrt(part) * reach, 2.0 + 2.0 * float(k));  // most looks go where things are near
            const vec2 off = way * vec2(far, -far);
            const int level = clamp(int(log2(far)) - 3, 1, 4);  // a square an eighth as wide as the way there
            const vec3 one = place(pixel + off, level) - here, other = place(pixel - off, level) - here;
            const vec2 lengths = max(vec2(length(one), length(other)), 1e-5), rises = vec2(dot(one, normal), dot(other, normal)) / lengths;
            // A look ends in the middle of a pixel, a little beside its line: so what belongs to the same flat face may seem to stand out of it.
            const vec2 counts = clamp((metres - lengths) / (metres * kFades), 0.0, 1.0) * clamp((rises - kFlat) / kFlat, 0.0, 1.0);
            high = max(high, mix(low, vec2(dot(one, to_eye), dot(other, to_eye)) / lengths, counts));
        }
        sum += length_in * between(high, n, cosine);
        whole += length_in * between(low, n, cosine);
    }
    open = clamp(sum / whole, 0.03, 1.0);  // so few lines do not add up to 1 where all is open, but to `whole`
}

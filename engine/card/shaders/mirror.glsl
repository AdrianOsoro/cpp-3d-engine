// What a surface mirrors of the things around it, as far as the picture before shows them: the way of the look is followed through the depths of
// that picture until it goes behind something. What lies outside that picture, or behind something in it, cannot be found, and there the caller
// takes the sky as it always did. Needs `frame`. MIRROR_AT: the first of three places for pictures.
#ifndef MIRROR_AT
#define MIRROR_AT 4
#endif
layout(set = 2, binding = MIRROR_AT) uniform sampler2D light_before;       // smooth light, see TimeSmoother
layout(set = 2, binding = MIRROR_AT + 1) uniform sampler2D near_before;    // nearest / metres, 0 for the sky, half as wide: depth_down.frag
layout(set = 2, binding = MIRROR_AT + 2) uniform sampler2D near_before_8;  // an eighth as wide

const int kMirrorSteps = 18, kMirrorHalves = 5;
const float kMirrorFar = 300.0;  // metres
const float kThick = 0.7;        // metres. The picture does not say how far things reach backwards; this is a guess for all of them

vec3 on_picture_before(vec3 p) {  // xy: from 0 to 1, z: 1 / metres ahead, which goes evenly along a straight line in the picture
    return vec3(0.5 + 0.5 * p.x / (p.z * frame.old_right.w), 0.5 - 0.5 * p.y / (p.z * frame.old_up.w), 1.0 / p.z);
}
// 1 / metres of what is seen there, 0 for the sky.
float before_at(vec2 at, bool coarse) { return (coarse ? textureLod(near_before_8, at, 0.0).r : textureLod(near_before, at, 0.0).r) / frame.old_forward.w; }

// rgb: the light from `direction`. a: how much of it was found, 0 where the caller has to do without. `side`: where the face looks.
// `spread`: how far looks stray, about the sine of an angle; the smoothing over time makes a soft picture out of them.
vec4 mirrored_in_picture(vec3 from_eye, vec3 side, vec3 direction, float spread) {
    if (frame.old_eye.w == 0.0) {
        return vec4(0.0);
    }
    const vec2 grain = fract(52.9829189 * fract(vec2(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)), dot(gl_FragCoord.yx + 31.0, vec2(0.06711056, 0.00583715)))) + frame.shown.w * vec2(1.0, 1.618034));
    if (spread > 0.0) {
        const float angle = 6.2831853 * grain.x, wide = spread * sqrt(grain.y / max(1.0 - grain.y * 0.9, 0.1));
        const vec3 across = normalize(cross(direction, abs(direction.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
        direction = normalize(direction + wide * (cos(angle) * across + sin(angle) * cross(direction, across)));
        if (dot(direction, side) <= 0.0) {
            return vec4(0.0);
        }
    }
    const float far = length(from_eye);
    const vec3 start = from_eye + frame.old_eye.xyz + side * (0.004 + 0.0015 * far);
    const vec3 p = vec3(dot(start, frame.old_right.xyz), dot(start, frame.old_up.xyz), dot(start, frame.old_forward.xyz));
    const vec3 d = vec3(dot(direction, frame.old_right.xyz), dot(direction, frame.old_up.xyz), dot(direction, frame.old_forward.xyz));
    if (p.z <= frame.old_forward.w) {
        return vec4(0.0);
    }
    const float ends = d.z < 0.0 ? min(kMirrorFar, (frame.old_forward.w * 1.01 - p.z) / d.z) : kMirrorFar;
    if (ends <= 0.0) {
        return vec4(0.0);
    }
    const vec3 a = on_picture_before(p), way = on_picture_before(p + d * ends) - a;
    // As far as the edge of the picture and no further.
    const vec2 to_edge = (mix(vec2(0.0), vec2(1.0), greaterThan(way.xy, vec2(0.0))) - a.xy) / mix(way.xy, vec2(1e-6), lessThan(abs(way.xy), vec2(1e-6)));
    const float most = min(1.0, min(to_edge.x, to_edge.y));
    if (most <= 0.0) {
        return vec4(0.0);
    }
    const float pixels = length(way.xy * most * vec2(textureSize(near_before, 0)));
    float last = 0.0;
    for (int k = 0; k < kMirrorSteps; ++k) {
        const float part = (float(k) + grain.y * 0.9 + 0.1) / float(kMirrorSteps), now = most * part * part;  // small steps at first: most things stand close by
        const vec3 at = a + way * now;
        const float seen = before_at(at.xy, pixels * (now - last) / most > 12.0);
        if (seen > at.z * 1.002) {  // the look is behind something
            float before = last, after = now;
            for (int i = 0; i < kMirrorHalves; ++i) {
                const float middle = 0.5 * (before + after);
                const vec3 there = a + way * middle;
                if (before_at(there.xy, false) > there.z) {
                    after = middle;
                } else {
                    before = middle;
                }
            }
            const vec3 found = a + way * after;
            const float thing = before_at(found.xy, false), deep = 1.0 / found.z - 1.0 / max(thing, 1e-6);  // metres behind its front
            const float thick = kThick + 0.03 / found.z;
            if (thing > 0.0 && deep < thick) {
                const vec2 edge = min(found.xy, 1.0 - found.xy);
                // The deeper behind the front, the less likely it is that the look has met the thing and not passed behind it.
                return vec4(textureLod(light_before, found.xy, 0.0).rgb, clamp(min(edge.x, edge.y) * 16.0, 0.0, 1.0) * clamp(1.5 - 1.5 * deep / thick, 0.0, 1.0));
            }
        }
        last = now;
    }
    return vec4(0.0);
}

// The mean of four pixels that the card works out together anyway: a soft mirror then is as even as with four looks, for the price of one. Colours
// come in and go out multiplied by a. Not inside an if: there the other three may be missing. A sharp mirror keeps its own.
vec4 shared_by_four(vec4 own, float spread) {
    const vec2 to_other = 1.0 - 2.0 * mod(floor(gl_FragCoord.xy), 2.0);
    const vec4 beside = own + dFdxFine(own) * to_other.x;
    const vec4 mean = 0.5 * (own + beside), below = mean + dFdyFine(mean) * to_other.y;
    return mix(own, max(0.5 * (mean + below), vec4(0.0)), smoothstep(0.0, 0.03, spread));
}

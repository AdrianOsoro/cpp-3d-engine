// What a surface mirrors of the things around it, as far as the picture before shows them: the way of the look is followed through the depths of
// that picture until it goes behind something. What lies outside that picture, or behind something in it, cannot be found, and there the caller
// takes the sky as it always did. Needs `frame`. MIRROR_AT: the first of three places for pictures.
#include "grain.glsl"
#ifndef MIRROR_AT
#define MIRROR_AT 4
#endif
layout(set = 2, binding = MIRROR_AT) uniform sampler2D light_before;       // smooth light, see TimeSmoother
layout(set = 2, binding = MIRROR_AT + 1) uniform sampler2D near_before;    // nearest / metres, 0 for the sky, half as wide: depth_down.frag
layout(set = 2, binding = MIRROR_AT + 2) uniform sampler2D near_before_8;  // an eighth as wide

const int kMirrorSteps = 18, kMirrorHalves = 5;
const int kSoftSteps = 10, kSoftHalves = 3;  // for looks that stray: what they find is smeared anyway
const float kSoft = 0.06;                    // from that `spread` on
const float kMirrorFar = 300.0;  // metres
const float kThickAtRims = 0.2;  // round things are thin there. Measured with engine_card_mirrors_test: with less or more of it more is missed or wrong
const float kThick = 0.7;        // metres. The picture does not say how far things reach backwards; this is a guess for all of them

vec3 on_picture_before(vec3 p) {  // xy: from 0 to 1, z: 1 / metres ahead, which goes evenly along a straight line in the picture
    return vec3(0.5 + 0.5 * p.x / (p.z * frame.old_right.w), 0.5 - 0.5 * p.y / (p.z * frame.old_up.w), 1.0 / p.z);
}
// 1 / metres of what is seen there, 0 for the sky.
float before_at(vec2 at, bool coarse) { return (coarse ? textureLod(near_before_8, at, 0.0).r : textureLod(near_before, at, 0.0).r) / frame.old_forward.w; }
// The same between the points of that picture. 1 / metres falls evenly across a flat face, so there it is exact, where the nearest point alone would make
// teeth of every straight line that is mirrored. Where the four around belong to different things only the nearest thing counts, as in the picture itself.
// `at` becomes the place in the picture that this was read from.
float before_between(inout vec2 at) {
    const vec2 size = vec2(textureSize(near_before, 0)), corner = floor(at * size - 0.5), part = at * size - 0.5 - corner;
    const vec4 four = textureGather(near_before, (corner + 1.0) / size).wzxy;  // left and right above, then below
    const float most = max(max(four.x, four.y), max(four.z, four.w)), least = min(min(four.x, four.y), min(four.z, four.w));
    if (least < most * 0.95) {
        const vec4 is = step(vec4(most), four);
        at = (corner + 0.5 + (is.x > 0.0 ? vec2(0.0) : is.y > 0.0 ? vec2(1.0, 0.0) : is.z > 0.0 ? vec2(0.0, 1.0) : vec2(1.0))) / size;
        return most / frame.old_forward.w;
    }
    const vec2 rows = mix(four.xz, four.yw, part.x);
    return mix(rows.x, rows.y, part.y) / frame.old_forward.w;
}

// rgb: the light from `direction`. a: how much of it was found, 0 where the caller has to do without. `side`: where the face looks.
// `spread`: how far looks stray, about the sine of an angle; the smoothing over time makes a soft picture out of them.
vec4 mirrored_in_picture(vec3 from_eye, vec3 side, vec3 direction, float spread) {
    if (frame.old_eye.w == 0.0) {
        return vec4(0.0);
    }
    const vec2 grain = fract(vec2(grain(gl_FragCoord.xy), grain(gl_FragCoord.yx + 31.0)) + frame.shown.w * vec2(1.0, 1.618034));
    if (spread > 0.0) {
        const float angle = 6.2831853 * grain.x, wide = spread * sqrt(grain.y / max(1.0 - grain.y * 0.9, 0.1));
        const vec3 across = normalize(cross(direction, abs(direction.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
        direction = normalize(direction + wide * (cos(angle) * across + sin(angle) * cross(direction, across)));
        if (dot(direction, side) <= 0.0) {
            return vec4(0.0);
        }
    }
    const float far = length(from_eye);
    // It begins a little above the face, or it would find that. Along the look itself, so that the image stays in its place; only a very flat look is lifted.
    const float off = 0.004 + 0.0015 * far, rises = max(dot(direction, side), 0.0) / 0.2;
    const vec3 start = from_eye + frame.old_eye.xyz + direction * (off / 0.2 / max(rises, 1.0)) + side * (off * max(1.0 - rises, 0.0));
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
    // A look that stays in one column or row reaches no edge there, and rounding alone says on which side: so first a number to divide by, and the edge after its sign.
    const vec2 moves = mix(way.xy, vec2(1e-6), lessThan(abs(way.xy), vec2(1e-6))), to_edge = (mix(vec2(0.0), vec2(1.0), greaterThan(moves, vec2(0.0))) - a.xy) / moves;
    const float most = min(1.0, min(to_edge.x, to_edge.y));
    if (most <= 0.0) {
        return vec4(0.0);
    }
    const float pixels = length(way.xy * most * vec2(textureSize(near_before, 0)));
    const int steps = spread > kSoft ? kSoftSteps : kMirrorSteps, halves = spread > kSoft ? kSoftHalves : kMirrorHalves;
    float last = 0.0;
    // Four steps are looked up at once: the card fetches them side by side, where one after the other each would wait for the one before.
    for (int k = 0; k < steps; k += 4) {
        const vec4 part = (float(k) + vec4(0.0, 1.0, 2.0, 3.0) + grain.y * 0.9 + 0.1) / float(steps), nows = most * part * part;  // small steps at first: most things stand close by
        const vec4 lasts = vec4(last, nows.xyz);
        const bvec4 coarse = greaterThan(pixels * (nows - lasts) / most, vec4(12.0));
        const vec3 at_0 = a + way * nows.x, at_1 = a + way * nows.y, at_2 = a + way * nows.z, at_3 = a + way * nows.w;
        vec4 seen;
        if (!coarse.w) {  // steps only grow, so the last is the longest
            seen = vec4(textureLod(near_before, at_0.xy, 0.0).r, textureLod(near_before, at_1.xy, 0.0).r, textureLod(near_before, at_2.xy, 0.0).r, textureLod(near_before, at_3.xy, 0.0).r) / frame.old_forward.w;
        } else if (coarse.x) {
            seen = vec4(textureLod(near_before_8, at_0.xy, 0.0).r, textureLod(near_before_8, at_1.xy, 0.0).r, textureLod(near_before_8, at_2.xy, 0.0).r, textureLod(near_before_8, at_3.xy, 0.0).r) / frame.old_forward.w;
        } else {
            seen = vec4(before_at(at_0.xy, false), before_at(at_1.xy, coarse.y), before_at(at_2.xy, coarse.z), before_at(at_3.xy, true));
        }
        const bvec4 behind = greaterThan(seen, vec4(at_0.z, at_1.z, at_2.z, at_3.z) * 1.002);
        last = nows.w;
        if (!any(behind)) {
            continue;
        }
        for (int j = 0; j < min(4, steps - k); ++j) {
            if (!behind[j]) {
                continue;
            }
            const float now = nows[j], last = lasts[j];
            float before = last, after = now;
            for (int i = 0; i < halves; ++i) {
                const float middle = 0.5 * (before + after);
                const vec3 there = a + way * middle;
                if (before_at(there.xy, false) > there.z) {
                    after = middle;
                } else {
                    before = middle;
                }
            }
            // The nearest points were enough to come close. From a little before to a little behind both lines are straight, so where they cross can be worked out.
            const float wider = 2.0 * (after - before) + 1.5 * most / max(pixels, 1.5);
            const vec3 start_of = a + way * max(before - wider, 0.0), end_of = a + way * min(after + wider, most);
            vec2 read = start_of.xy;
            const float above = start_of.z - before_between(read);
            read = end_of.xy;
            const float under = before_between(read) - end_of.z;
            const vec3 found = above > 0.0 && under > 0.0 && under < end_of.z * 0.02 ? mix(start_of, end_of, above / (above + under)) : a + way * after;
            read = found.xy;
            const float thing = before_between(read), deep = 1.0 / found.z - 1.0 / max(thing, 1e-6);  // metres behind its front
            const float thick = (read == found.xy ? kThick : kThickAtRims) + 0.03 / found.z;
            if (thing > 0.0 && deep < thick) {
                const vec2 edge = min(found.xy, 1.0 - found.xy);
                // The deeper behind the front, the less likely it is that the look has met the thing and not passed behind it.
                return vec4(textureLod(light_before, read, 0.0).rgb, clamp(min(edge.x, edge.y) * 16.0, 0.0, 1.0) * clamp(1.5 - 1.5 * deep / thick, 0.0, 1.0));
            }
        }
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

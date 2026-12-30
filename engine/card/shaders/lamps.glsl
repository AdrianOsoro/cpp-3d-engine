// The light of lamps near a point. view/lamps.cpp has the same sums, and fills in which lamps reach which part of the view. Needs `frame` and
// surface.glsl and shadow.glsl. A program with more pictures than the eight of sky, shadows, cells and what mirrors says before where the two lists stand.
#ifndef LAMPS_AT
#define LAMPS_AT 8
#endif
layout(std430, set = 2, binding = LAMPS_AT) readonly buffer LampLists { uvec2 lamp_boxes[16 * 9 * 24]; uint lamp_lists[]; };  // a box: from where in the lists, how many
layout(std430, set = 2, binding = LAMPS_AT + 1) readonly buffer Lamps { vec4 lamps[]; };  // two each: from the eye, and how far it reaches; its light, and 0 or what lamp_arrives() wants to know

vec3 light_of_lamps(vec3 colour, vec2 look, vec3 normal, vec3 from_eye) {
    vec3 sum = vec3(0.0);
    if (frame.shown.z == 0.0) {  // there are none
        return sum;
    }
    const float depth = max(dot(from_eye, frame.forward.xyz), 1e-3);
    const int layer = depth < 1.0 ? 0 : min(1 + int(log2(depth) * (22.0 / log2(400.0))), 23);
    const vec2 part = vec2(dot(from_eye, frame.right.xyz) / frame.right.w, dot(from_eye, frame.up.xyz) / frame.up.w) / depth;
    const ivec2 at = clamp(ivec2(floor((part * 0.5 + 0.5) * vec2(16.0, 9.0))), ivec2(0), ivec2(15, 8));
    const uvec2 box = lamp_boxes[(layer * 9 + at.y) * 16 + at.x];
    const vec3 to_eye = -normalize(from_eye);
    for (uint i = 0u; i < box.y; ++i) {
        const uint lamp = 2u * lamp_lists[box.x + i];
        const vec4 where = lamps[lamp];
        const vec3 way = where.xyz - from_eye;
        const float metres = length(way);
        if (metres < where.w && metres >= 1e-4) {
            const float close = metres / where.w, window = max(1.0 - close * close * close * close, 0.0);
            sum += lamps[lamp + 1u].rgb * back_from_sun(colour, look, normal, to_eye, way / metres) * (window * window / max(metres * metres, 0.01));
        }
    }
    return sum;
}

// The same of the few lamps with shadows, which come last in the buffer and are in no list. It is a function of its own to be called last of
// all, when next to nothing has to be kept: called in the midst of the rest it took 96 registers instead of 80, and as those decide how many
// pixels the card works on at once, a thousand lamps without shadows became 19 % dearer; so it is 5 %.
vec3 light_of_shadowed_lamps(vec3 colour, vec2 look, vec3 normal, vec3 side, vec3 from_eye) {
    vec3 sum = vec3(0.0);
    if (frame.clouds_see.w == 0.0) {
        return sum;
    }
    const vec3 to_eye = -normalize(from_eye);
    for (uint left = uint(frame.clouds_see.w); left > 0u; --left) {
        const uint lamp = 2u * (uint(frame.shown.z) - left);
        const vec4 where = lamps[lamp];
        const vec3 way = where.xyz - from_eye;
        const float metres = length(way);
        if (metres < where.w && metres >= 1e-4) {
            const vec4 light = lamps[lamp + 1u];
            const float close = metres / where.w, window = max(1.0 - close * close * close * close, 0.0);
            const vec3 back = light.rgb * back_from_sun(colour, look, normal, to_eye, way / metres) * (window * window / max(metres * metres, 0.01));
            if (back != vec3(0.0)) {
                sum += back * lamp_arrives(-way, side, light.w, where.w);
            }
        }
    }
    return sum;
}

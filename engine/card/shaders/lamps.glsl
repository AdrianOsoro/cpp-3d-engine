// The light of lamps near a point. view/lamps.cpp has the same sums, and fills in which lamps reach which part of the view. Needs `frame` and
// surface.glsl. A program with more pictures than the four of sky, shadows and cells says before where the two lists stand.
#ifndef LAMPS_AT
#define LAMPS_AT 7
#endif
layout(std430, set = 2, binding = LAMPS_AT) readonly buffer LampLists { uvec2 lamp_boxes[16 * 9 * 24]; uint lamp_lists[]; };  // a box: from where in the lists, how many
layout(std430, set = 2, binding = LAMPS_AT + 1) readonly buffer Lamps { vec4 lamps[]; };  // two each: from the eye, and how far it reaches; its light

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

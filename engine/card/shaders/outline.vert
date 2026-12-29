#version 450
// The twelve edges of a box in the world, each a strip of the same width on the screen however far away it is.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(set = 1, binding = 0) uniform Frames { Frame frame; };
layout(set = 1, binding = 1) uniform Boxes {
    vec4 low;   // from the eye; w: half the strip's width, for a picture that is 2 wide
    vec4 high;  // w: the same for a picture that is 2 high
};

vec4 seen(vec3 at) {
    const float deep = dot(at, frame.forward.xyz);
    return vec4(dot(at, frame.right.xyz) / frame.right.w + frame.shift.x * deep, dot(at, frame.up.xyz) / frame.up.w + frame.shift.y * deep, frame.forward.w, deep);
}

void main() {
    // Edges 0 to 3 run along x, 4 to 7 along y, 8 to 11 along z.
    const int edge = gl_VertexIndex / 6, axis = edge / 4, corner = gl_VertexIndex % 6;
    vec3 from = vec3(0.0);
    from[(axis + 1) % 3] = float(edge & 1);
    from[(axis + 2) % 3] = float(edge >> 1 & 1);
    vec3 to = from;
    to[axis] = 1.0;
    vec4 a = seen(mix(low.xyz, high.xyz, from)), b = seen(mix(low.xyz, high.xyz, to));
    // An end behind the eye is drawn in to just before it, or the strip would turn inside out.
    const float nearest = frame.forward.w;
    if (a.w < nearest && b.w < nearest) {
        gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    if (a.w < nearest) {
        a = mix(a, b, (nearest - a.w) / (b.w - a.w));
    }
    if (b.w < nearest) {
        b = mix(b, a, (nearest - b.w) / (a.w - b.w));
    }
    const vec2 half_strip = vec2(low.w, high.w);
    const vec2 along = normalize((b.xy / b.w - a.xy / a.w) / half_strip + vec2(1e-6, 0.0));
    const vec2 across = vec2(-along.y, along.x);
    const bool at_end = corner == 1 || corner == 2 || corner == 4, left = corner == 2 || corner == 4 || corner == 5;
    vec4 at = at_end ? b : a;
    at.xy += ((left ? across : -across) + (at_end ? along : -along)) * half_strip * at.w;
    at.z *= 1.002;  // a hair nearer than the faces it runs along
    gl_Position = at;
}

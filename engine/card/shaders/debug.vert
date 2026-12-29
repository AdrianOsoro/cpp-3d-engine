#version 450
#extension GL_GOOGLE_include_directive : require 
#include "common.glsl"

struct LineEnd {
    vec3 at;        // from the eye, in meters 
    uint colour;    // four bytes in one number 

};
layout(std430, set=0, binding = 0) readonly buffer LineEnds { LineEnd ends[]; };
layout(set = 1, binding = 0) uniform Frames { Frame frame; };

layout(location = 0) out vec4 colour;

void main() {
    //1. Which end am I?
    const LineEnd end = ends[gl_VertexIndex];

    // 2. 4 packed bytes -> 4 floats from 0 to 1 
    colour = unpackUnorm4x8(end.colour);

    // 3. how far right / up / ahead of the eye in meters
    const float right = dot(end.at, frame.right.xyz);
    const float up    = dot(end.at, frame.up.xyz);
    const float deep  = dot(end.at, frame.forward.xyz);

    // 4. hand it to the card, which divides x, y and z by the last number
    gl_Position = vec4(right / frame.right.w,
            up / frame.up.w,
            frame.forward.w * 1.002,
            deep);
}

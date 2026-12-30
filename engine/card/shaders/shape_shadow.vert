#version 450
// Draws shapes into a shadow map, see shadow.vert.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "shape.glsl"

void main() {
    const vec3 at = place_in(things[first.x + gl_InstanceIndex], corners[gl_VertexIndex].at.xyz) + shift.xyz;
    gl_Position = vec4(dot(at, frame.right.xyz) / frame.right.w, -dot(at, frame.up.xyz) / frame.up.w, dot(at, frame.forward.xyz) / frame.forward.w * 0.5 + 0.5, 1.0);
}

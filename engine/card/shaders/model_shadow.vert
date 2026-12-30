#version 450
// Draws models into a shadow map, see shadow.vert. Glass throws none.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "model.glsl"

void main() {
    const Corner corner = corner_of_model();
    const vec3 at = corner.at + shift.xyz;
    gl_Position = corner.wanted ? vec4(dot(at, frame.right.xyz) / frame.right.w, -dot(at, frame.up.xyz) / frame.up.w, dot(at, frame.forward.xyz) / frame.forward.w * 0.5 + 0.5, 1.0) : vec4(0.0, 0.0, 0.0, 1.0);
}

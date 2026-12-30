#version 450
// Models of boxes: each box is 36 corners, worked out here. One draw call shows all things that have the same model.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

#include "model.glsl"

layout(location = 0) out vec3 from_eye;
layout(location = 1) flat out vec4 material;
layout(location = 2) out vec3 normal;
layout(location = 3) flat out vec2 look;

void main() {
    const Corner corner = corner_of_model();
    from_eye = corner.at;
    material = corner.material;
    look = corner.look;
    normal = corner.normal;
    // Depth as in world.vert. What is not wanted becomes a single point, which covers no pixel.
    gl_Position = corner.wanted ? vec4(dot(from_eye, frame.right.xyz) / frame.right.w, dot(from_eye, frame.up.xyz) / frame.up.w, frame.forward.w, dot(from_eye, frame.forward.xyz)) : vec4(0.0, 0.0, 0.0, 1.0);
}

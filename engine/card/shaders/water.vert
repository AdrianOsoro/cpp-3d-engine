#version 450
// Water that is cells of a world.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "rectangles.glsl"
#include "on_picture.glsl"

layout(location = 0) out vec3 from_eye;
layout(location = 1) flat out vec3 outward;
layout(location = 2) flat out uint kind;

void main() {
    const Corner corner = this_corner();
    from_eye = corner.from_eye;
    outward = vec3(0.0);
    outward[corner.side >> 1] = (corner.side & 1u) == 0u ? 1.0 : -1.0;
    kind = uint(max(-corner.material.a, 1.0)) - 1u;
    gl_Position = on_picture(from_eye);
}

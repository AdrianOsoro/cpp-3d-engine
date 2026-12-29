#version 450
// The corners of all rectangles of cells.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "rectangles.glsl"
#include "on_picture.glsl"

layout(location = 0) out vec3 from_eye;
layout(location = 1) flat out vec4 material;
layout(location = 2) flat out uint side;

void main() {
    const Corner corner = this_corner();
    from_eye = corner.from_eye;
    material = corner.material;
    side = corner.side;
    gl_Position = on_picture(from_eye);
}

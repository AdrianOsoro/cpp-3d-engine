#version 450
// The corners of all rectangles of cells.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "rectangles.glsl"
#include "on_picture.glsl"

layout(location = 0) out vec3 from_eye;
layout(location = 1) flat out vec4 material;
layout(location = 2) flat out uint side;
layout(location = 2, component = 1) flat out uint cells;
layout(location = 3) centroid out vec3 in_cells;  // the place in the section, counted in cells; never beyond the face
layout(location = 4) flat out vec2 look;  // how rough, how much metal
layout(location = 4, component = 2) flat out float pattern;

void main() {
    const Corner corner = this_corner();
    from_eye = corner.from_eye;
    material = corner.material;
    look = corner.look;
    pattern = corner.pattern;
    side = corner.side;
    cells = corner.cells;
    in_cells = corner.in_cells;
    gl_Position = on_picture(from_eye);
}

#version 450
// As world.vert, for what moves by itself. It also says where each corner was in the picture before.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "rectangles.glsl"
#include "on_picture.glsl"

// Three rows for each thing: they turn and shift a point counted from the eye to where it was, counted from the old eye. So they are good
// for things that turn, too. All 0 if nobody knows where it was.
layout(std430, set = 0, binding = 3) readonly buffer Thens { vec4 rows[]; };
layout(set = 1, binding = 1) uniform Things { uint first; };  // place that belongs to a thing

layout(location = 0) out vec3 from_eye;
layout(location = 1) flat out vec4 material;
layout(location = 2) flat out uint side;
layout(location = 2, component = 1) flat out uint cells;
layout(location = 3) centroid out vec3 in_cells;
layout(location = 6) out vec3 from_old_eye;
layout(location = 5) flat out vec2 look;
layout(location = 5, component = 2) flat out float pattern;

void main() {
    const Corner corner = this_corner();
    from_eye = corner.from_eye;
    material = corner.material;
    look = corner.look;
    pattern = corner.pattern;
    side = corner.side;
    cells = corner.cells;
    in_cells = corner.in_cells;
    const uint row = 3u * (gl_InstanceIndex - first);
    from_old_eye = vec4(from_eye, 1.0) * mat3x4(rows[row], rows[row + 1u], rows[row + 2u]);
    gl_Position = on_picture(from_eye);
}

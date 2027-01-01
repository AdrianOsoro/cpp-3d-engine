#version 450
// As shape.vert, for things that say who they are. It also says where each corner was in the picture before.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "shape.glsl"
#include "shape_corner.glsl"

layout(std430, set = 0, binding = 3) readonly buffer Thens { vec4 thens[]; };  // three rows for each thing, from the old eye. All 0 if nobody knows
layout(std430, set = 0, binding = 4) readonly buffer Befores { ShapeCorner befores[]; };  // the corners then: of a shape that does not change, the same
layout(location = 6) out vec3 from_old_eye;

void main() {
    put_corner();
    const uint row = 3u * (first.x + gl_InstanceIndex);
    const vec4 own = vec4(befores[uint(gl_VertexIndex) + first.z].at.xyz, 1.0);
    from_old_eye = vec3(dot(thens[row], own), dot(thens[row + 1u], own), dot(thens[row + 2u], own));
}

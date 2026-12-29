#version 450
// Water that is no cells but one plain surface: see WaterSurface in view/water.hpp.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(set = 1, binding = 0) uniform Frames { Frame frame; };
layout(set = 1, binding = 1) uniform Surfaces {
    vec4 corner;  // from the eye; w: which water, counted from 0
    vec4 along, across;
};
#include "on_picture.glsl"

layout(location = 0) out vec3 from_eye;
layout(location = 1) flat out vec3 outward;
layout(location = 2) flat out uint kind;

void main() {
    // Two triangles, corners 0 1 2 and 2 1 3: anticlockwise as seen from the side that `outward` points to.
    const uint i = gl_VertexIndex < 3 ? gl_VertexIndex : gl_VertexIndex == 3 ? 2u : gl_VertexIndex == 4 ? 1u : 3u;
    from_eye = corner.xyz + float(i & 1u) * along.xyz + float(i >> 1) * across.xyz;
    outward = normalize(cross(along.xyz, across.xyz));
    kind = uint(corner.w);
    gl_Position = on_picture(from_eye);
}

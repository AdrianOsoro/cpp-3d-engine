#version 450
// Models of boxes: each box is 36 corners, worked out here. One draw call shows all things that have the same model.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

// First the boxes, three words of four numbers each:
//   lowest corner, part; highest corner, nothing; the colours of its six sides, 16 bits each, and nothing
// then the palette, one word for each colour: red, green, blue, and opacity + 2 if it glows.
layout(std430, set = 0, binding = 0) readonly buffer Models { uvec4 model[]; };
layout(std430, set = 0, binding = 1) readonly buffer Placements { vec4 rows[]; };  // three for each part of each thing, from the eye
layout(std430, set = 0, binding = 2) readonly buffer Variants { uint variants[]; };  // one for each thing
layout(set = 1, binding = 0) uniform Frames { Frame frame; };
layout(set = 1, binding = 1) uniform Groups {
    uvec4 group;  // its first placement, its first thing, how many parts and colours the model has
    uvec4 more;   // where the palette begins; 1 if what is clear is wanted, 0 if what is solid
};

layout(location = 0) out vec3 from_eye;
layout(location = 1) flat out vec4 material;
layout(location = 2) out vec3 normal;

// The corners of a box's side, by the bits of their number: 1 is high x, 2 high y, 4 high z. draw/models.cpp has the same.
const uint kCorners[24] = uint[](1, 3, 7, 5, 0, 4, 6, 2, 2, 6, 7, 3, 0, 1, 5, 4, 4, 5, 7, 6, 0, 2, 3, 1);
const uint kTwoTriangles[6] = uint[](0, 1, 2, 0, 2, 3);

void main() {
    const uint box = gl_VertexIndex / 36 * 3, side = gl_VertexIndex % 36 / 6;
    const uint corner = kCorners[side * 4 + kTwoTriangles[gl_VertexIndex % 6]];
    const uint thing = gl_InstanceIndex;
    const uint colour = model[box + 2][side >> 1] >> (side & 1u) * 16u & 0xffffu;
    material = uintBitsToFloat(model[more.x + variants[group.y + thing] * group.w + colour]);
    const bool clear = (material.a >= 2.0 ? material.a - 2.0 : material.a) < 1.0;
    const vec3 low = uintBitsToFloat(model[box].xyz), high = uintBitsToFloat(model[box + 1].xyz);
    const vec4 at = vec4(mix(low, high, bvec3(corner & 1u, corner & 2u, corner & 4u)), 1.0);
    const uint row = (group.x + thing * group.z + model[box].w) * 3u;
    from_eye = vec3(dot(rows[row], at), dot(rows[row + 1], at), dot(rows[row + 2], at));
    const uint axis = side >> 1;
    normal = vec3(rows[row][axis], rows[row + 1][axis], rows[row + 2][axis]) * ((side & 1u) == 0u ? 1.0 : -1.0);
    // Depth as in world.vert. A side for the other pass becomes a single point, which covers no pixel.
    gl_Position = clear != (more.y == 1u) ? vec4(0.0, 0.0, 0.0, 1.0)
                                          : vec4(dot(from_eye, frame.right.xyz) / frame.right.w, dot(from_eye, frame.up.xyz) / frame.up.w, frame.forward.w, dot(from_eye, frame.forward.xyz));
}

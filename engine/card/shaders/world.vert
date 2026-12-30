#version 450
// Rectangles come straight from a storage buffer, 16 bytes each, instead of four separate corners.
//   x: the lowest corner in sixteenths of a cell, 10 bits for each of x, y, z
//   y: material in 16 bits, side in 3
//   z: width - 1 in 9 bits, height - 1 in 9 bits
//   w: where in this buffer the cells of its section begin, see corners.glsl
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(std430, set = 0, binding = 0) readonly buffer Rectangles { uvec4 rectangles[]; };
layout(std430, set = 0, binding = 1) readonly buffer Places { vec4 places[]; };        // of sections: corner, and metres in a sixteenth
layout(std430, set = 0, binding = 2) readonly buffer Materials { vec4 materials[]; };  // two each: colour, and opacity + 2 if it glows; how rough, how much metal
layout(set = 1, binding = 0) uniform Frames { Frame frame; };

layout(location = 0) out vec3 from_eye;
layout(location = 1) flat out vec4 material;
layout(location = 2) flat out uint side;
layout(location = 2, component = 1) flat out uint cells;
layout(location = 3) centroid out vec3 in_cells;  // the place in the section, counted in cells; never beyond the face
layout(location = 4) flat out vec2 look;  // how rough, how much metal

void main() {
    const uvec4 rectangle = rectangles[gl_VertexIndex >> 2];
    const uint corner = gl_VertexIndex & 3;
    side = rectangle.y >> 16 & 7u;
    const uint number = (rectangle.y & 0xffffu) * 2u;
    material = materials[number];
    look = materials[number + 1u].xy;
    // Corners go round anticlockwise as seen from outside. Which way that is along u and v depends on the side.
    const uint axis = side >> 1;
    const bool forward = (axis == 2u) == ((side & 1u) == 0u);
    const vec2 far = vec2(forward ? corner == 1u || corner == 2u : corner == 2u || corner == 3u,
                          forward ? corner == 2u || corner == 3u : corner == 1u || corner == 2u);
    const vec2 size = vec2(rectangle.z & 0x1ffu, rectangle.z >> 9 & 0x1ffu) + 1.0;
    const uint u = axis == 0u ? 2u : 0u, v = axis == 1u ? 2u : 1u;
    vec3 at = vec3(rectangle.x & 0x3ffu, rectangle.x >> 10 & 0x3ffu, rectangle.x >> 20 & 0x3ffu);
    at[u] += far.x * size.x;
    at[v] += far.y * size.y;
    cells = rectangle.w;
    in_cells = at / 16.0;
    const vec4 place = places[gl_InstanceIndex];
    at = place.xyz + at * place.w;
    // Where rectangles of different sizes meet, rounding leaves single pixels open. A hair more on each side covers them.
    const float grow = max(dot(at, frame.forward.xyz), frame.forward.w) * frame.eye_rest.w;
    at[u] += (far.x * 2.0 - 1.0) * grow;
    at[v] += (far.y * 2.0 - 1.0) * grow;
    from_eye = at;
    // Depth runs from 1 at the nearest plane to 0 without end: floats are finest near 0, so far things get the precision
    // that they need, and nothing is ever too far to draw.
    gl_Position = vec4(dot(at, frame.right.xyz) / frame.right.w, dot(at, frame.up.xyz) / frame.up.w, frame.forward.w, dot(at, frame.forward.xyz));
}

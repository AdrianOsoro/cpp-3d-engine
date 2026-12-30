#version 450
// Draws the land into a shadow map: how far along each ray of the sun is the first thing that it meets? See view/sun_view.hpp.
// The same rectangles as in world.vert, but the "eye" is the middle of the map, and nothing gets smaller with distance,
// because the sun is so far away that its rays are parallel.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(std430, set = 0, binding = 0) readonly buffer Rectangles { uvec4 rectangles[]; };  // see world.vert
layout(std430, set = 0, binding = 1) readonly buffer Places { vec4 places[]; };           // of sections, from the map's middle
layout(set = 1, binding = 0) uniform Frames { Frame frame; };                             // forward is away from the sun

layout(location = 0) out vec3 from_middle;
layout(location = 1) flat out uint side;

void main() {
    const uvec4 rectangle = rectangles[gl_VertexIndex >> 2];
    const uint corner = gl_VertexIndex & 3;
    side = rectangle.y >> 16 & 7u;
    const uint axis = side >> 1, u = axis == 0u ? 2u : 0u, v = axis == 1u ? 2u : 1u;
    const vec2 far = vec2(corner == 1u || corner == 2u, corner >= 2u);
    const vec4 place = places[gl_InstanceIndex];
    vec3 at = vec3(rectangle.x & 0x3ffu, rectangle.x >> 10 & 0x3ffu, rectangle.x >> 20 & 0x3ffu);
    at[u] += far.x * float((rectangle.z & 0x1ffu) + 1u);
    at[v] += far.y * float((rectangle.z >> 9 & 0x1ffu) + 1u);
    at = place.xyz + at * place.w;
    at[u] += (far.x * 2.0 - 1.0) * frame.eye_rest.w;  // a hair more on each side, or light falls through between two rectangles
    at[v] += (far.y * 2.0 - 1.0) * frame.eye_rest.w;
    from_middle = at;
    // -1 to 1 across the map, and 0 to 1 from the sun's side to the far one. What is nearer to the sun than 0 is not cut
    // off but counts as 0 (see enable_depth_clip in shadows.cpp): a tall tower far outside still throws its shadow.
    gl_Position = vec4(dot(at, frame.right.xyz) / frame.right.w, -dot(at, frame.up.xyz) / frame.up.w,
                       dot(at, frame.forward.xyz) / frame.forward.w * 0.5 + 0.5, 1.0);
}

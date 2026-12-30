#version 450
// Draws shapes into a shadow map, see shadow.vert.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "shape.glsl"
#include "onto_map.glsl"

void main() {
    const vec3 at = place_in(things[first.x + gl_InstanceIndex], corners[gl_VertexIndex].at.xyz) + shift.xyz;
    gl_Position = onto_map(at);
}

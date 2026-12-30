#version 450
// Draws models into a shadow map, see shadow.vert. Glass throws none.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "model.glsl"
#include "onto_map.glsl"

void main() {
    const Corner corner = corner_of_model();
    const vec3 at = corner.at + shift.xyz;
    gl_Position = corner.wanted ? onto_map(at) : vec4(0.0, 0.0, 0.0, 1.0);
}

#version 450
// As model.vert, for things that say who they are. It also says where each corner was in the picture before.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

#include "model.glsl"
#include "on_picture.glsl"

layout(std430, set = 0, binding = 3) readonly buffer Thens { vec4 thens[]; };  // as rows[], but from the old eye. All 0 if nobody knows

layout(location = 0) out vec3 from_eye;
layout(location = 1) flat out vec4 material;
layout(location = 2) out vec3 normal;
layout(location = 3) flat out vec2 look;
layout(location = 6) out vec3 from_old_eye;

void main() {
    const Corner corner = corner_of_model();
    from_eye = corner.at;
    material = corner.material;
    look = corner.look;
    normal = corner.normal;
    from_old_eye = vec3(dot(thens[corner.row], corner.own), dot(thens[corner.row + 1u], corner.own), dot(thens[corner.row + 2u], corner.own));
    // What is not wanted becomes a single point, which covers no pixel.
    gl_Position = corner.wanted ? on_picture(from_eye) : vec4(0.0, 0.0, 0.0, 1.0);
}

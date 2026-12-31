#version 450
// Shapes as they are seen from the place from which the surroundings are taken, see surroundings.glsl. Of what they mirror only the sky is there.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#define BOTH_SIDES
#define TAKES_SURROUNDINGS
#include "shape_colour.glsl"
#include "cut_shape.glsl"

layout(location = 0) out vec4 colour;

void main() {
    if (over.w > 0.0) {
        cut_holes();
    } else {
        gl_SampleMask[0] = gl_SampleMaskIn[0];  // whoever writes it sometimes has to write it always
    }
    colour = vec4(colour_of_shape().rgb, 1.0);
}

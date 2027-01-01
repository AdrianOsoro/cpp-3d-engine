#version 450
// As shape_around.frag, for materials that have SurfaceMaps.
#extension GL_GOOGLE_include_directive : require
#define MAPPED
#define BOTH_SIDES
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#define TAKES_SURROUNDINGS
#include "shape_colour.glsl"
#include "mapped_colour.glsl"
#include "cut_shape.glsl"

layout(location = 0) out vec4 colour;

void main() {
    if (!gl_FrontFacing && !is(kBothSides)) {
        discard;
    }
    if (over.w > 0.0) {
        cut_holes();
    } else {
        gl_SampleMask[0] = gl_SampleMaskIn[0];  // see shape_around.frag
    }
    colour = vec4(colour_of_mapped().rgb, 1.0);
}

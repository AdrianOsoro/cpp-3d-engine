#version 450
#extension GL_GOOGLE_include_directive : require
// The second half of FSR 1 (RCAS): sharpens the picture that has been made larger, as far as nothing gets a false rim.
#define A_GPU 1
#define A_GLSL 1
#include "ffx_a.h"
#include "grain.glsl"

layout(set = 2, binding = 0) uniform sampler2D picture;

layout(location = 0) in vec2 at;
layout(location = 0) out vec4 colour;

// 0 is the sharpest, each 1 more halves it. AMD's sample takes 0.2, but our pictures are crisp already: that gave them more
// contrast than the full picture has. At 2 the contrast is the same, and the difference to the full picture the smallest.
const float kLess = 2.0;

#define FSR_RCAS_F 1
AF4 FsrRcasLoadF(ASU2 p) { return texelFetch(picture, clamp(p, ASU2(0), textureSize(picture, 0) - 1), 0); }
void FsrRcasInputF(inout AF1 r, inout AF1 g, inout AF1 b) {}
#include "ffx_fsr1.h"

void main() {
    AU4 how;
    FsrRcasCon(how, kLess);
    AF3 made;
    FsrRcasF(made.r, made.g, made.b, AU2(gl_FragCoord.xy), how);
    colour = vec4(made + between_steps(gl_FragCoord.xy), 1.0);  // see finish.frag, which has left this to us
}

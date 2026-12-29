#version 450
#extension GL_GOOGLE_include_directive : require
// The first half of FSR 1 (EASU): makes the picture larger, and looks along edges so that they do not turn into stairs.
// With whole 32-bit numbers, because SDL does not ask the card for its 16-bit ones.
#define A_GPU 1
#define A_GLSL 1
#include "ffx_a.h"

layout(set = 2, binding = 0) uniform sampler2D picture;
layout(set = 3, binding = 0) uniform Sizes { vec2 from, to; };

layout(location = 0) in vec2 at;
layout(location = 0) out vec4 colour;

#define FSR_EASU_F 1
AF4 FsrEasuRF(AF2 p) { return textureGather(picture, p, 0); }
AF4 FsrEasuGF(AF2 p) { return textureGather(picture, p, 1); }
AF4 FsrEasuBF(AF2 p) { return textureGather(picture, p, 2); }
#include "ffx_fsr1.h"

void main() {
    AU4 a, b, c, d;
    FsrEasuCon(a, b, c, d, from.x, from.y, from.x, from.y, to.x, to.y);
    AF3 made;
    FsrEasuF(made, AU2(gl_FragCoord.xy), a, b, c, d);
    colour = vec4(made, 1.0);
}

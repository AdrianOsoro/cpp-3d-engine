#version 450
// A debug line has the colour it was given: no sun, no shade, no haze. finish.frag will turn light into the colours of a screen, so
// this goes the same way backwards first.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "tone.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };

layout(location = 0) in vec4 colour;
layout(location = 0) out vec4 made;

void main() { made = vec4(to_light(colour.rgb, frame.shown.x), colour.a); }

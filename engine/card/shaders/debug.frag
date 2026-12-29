#version 450
// A debug line has the colour it was given: no light, no haze. finish.frag will turn light into the colours of a screen, so
// this goes the same way backwards first.

layout(location = 0) in vec4 colour;
layout(location = 0) out vec4 made;

void main() {
    const vec3 shown = pow(colour.rgb, vec3(2.2));
    made = vec4(shown / (1.12 - 0.35 * shown), colour.a);
}

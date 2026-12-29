#version 450
// A debug line has the colour it was given: no light, no haze.

layout(location = 0) in vec4 colour;
layout(location = 0) out vec4 made;

void main() {
    made = colour;
}

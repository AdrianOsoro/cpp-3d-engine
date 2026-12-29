#version 450
// Boxes on top of the finished picture, one instance each, 12 bytes as in FlatBox: x and y, width and height, colour.
layout(std430, set = 0, binding = 0) readonly buffer Boxes { uint words[]; };
layout(set = 1, binding = 0) uniform Sizes { vec2 picture; };

layout(location = 0) flat out vec4 colour;

ivec2 two(uint word) { return ivec2(bitfieldExtract(int(word), 0, 16), bitfieldExtract(int(word), 16, 16)); }

void main() {
    const uint first = gl_InstanceIndex * 3;
    const vec2 far = vec2(gl_VertexIndex == 1 || gl_VertexIndex == 2 || gl_VertexIndex == 4, gl_VertexIndex == 2 || gl_VertexIndex == 4 || gl_VertexIndex == 5);
    const vec2 at = (vec2(two(words[first])) + far * vec2(two(words[first + 1]))) / picture;
    colour = unpackUnorm4x8(words[first + 2]);
    gl_Position = vec4(at.x * 2.0 - 1.0, 1.0 - at.y * 2.0, 0.0, 1.0);
}

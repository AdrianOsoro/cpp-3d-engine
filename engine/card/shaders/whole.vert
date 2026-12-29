#version 450
// One triangle over the whole picture, at the greatest depth.
layout(location = 0) out vec2 at;  // -1..1, up is positive

void main() {
    at = vec2(gl_VertexIndex == 1 ? 3.0 : -1.0, gl_VertexIndex == 2 ? 3.0 : -1.0);
    gl_Position = vec4(at, 0.0, 1.0);
}

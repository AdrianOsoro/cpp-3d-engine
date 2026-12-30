#version 450
// A depth picture half as wide, for looks that go far: see occlusion.frag. nearest / metres falls evenly across a flat face, so the mean of
// four is exactly what lies in their middle. Where the four belong to different things only the nearer ones count.
layout(set = 2, binding = 0) uniform sampler2D larger;
layout(location = 0) in vec2 at;
layout(location = 0) out float depth;

void main() {
    const ivec2 first = ivec2(gl_FragCoord.xy) * 2;
    const vec4 four = vec4(texelFetch(larger, first, 0).r, texelFetch(larger, first + ivec2(1, 0), 0).r, texelFetch(larger, first + ivec2(0, 1), 0).r, texelFetch(larger, first + ivec2(1, 1), 0).r);
    const float most = max(max(four.x, four.y), max(four.z, four.w));
    const vec4 near = step(vec4(most * 0.9), four);
    depth = most <= 0.0 ? 0.0 : dot(four, near) / dot(near, vec4(1.0));
}

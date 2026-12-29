#version 450
// From light, which has no upper end, to what a screen can show. Glass must be blended before this, so it comes last.
layout(set = 2, binding = 0) uniform sampler2D light;

layout(location = 0) in vec2 at;
layout(location = 0) out vec4 colour;

void main() {
    vec3 l = texelFetch(light, ivec2(gl_FragCoord.xy), 0).rgb;
    l = l / (1.0 + l * 0.35) * 1.12;  // bright places keep some difference
    colour = vec4(clamp(pow(l, vec3(1.0 / 2.2)), 0.0, 1.0), 1.0);
}

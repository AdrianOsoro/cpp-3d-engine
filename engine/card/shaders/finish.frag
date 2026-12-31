#version 450
// From light to what a screen can show. Glass must be blended before this, so it comes last.
#extension GL_GOOGLE_include_directive : require
#include "grain.glsl"
#include "tone.glsl"

layout(set = 2, binding = 0) uniform sampler2D light;
layout(set = 2, binding = 1) uniform sampler2D glow;
layout(set = 2, binding = 2) uniform sampler2D eye;  // one pixel, see eye.frag
layout(set = 3, binding = 0) uniform Finish { float exposure, astray, adapts, divided; };  // astray: the share of the light that goes into the glow; adapts: whether there is an eye; divided: 0 if the picture will still be enlarged

layout(location = 0) in vec2 at;
layout(location = 0) out vec4 colour;

void main() {
    vec3 bright = texelFetch(light, ivec2(gl_FragCoord.xy), 0).rgb;
    if (astray > 0.0) {
        bright = mix(bright, textureLod(glow, vec2(at.x, -at.y) * 0.5 + 0.5, 0.0).rgb, astray);
    }
    const vec3 shown = to_screen(bright, adapts > 0.0 ? exposure * texelFetch(eye, ivec2(0), 0).r : exposure);
    colour = vec4(shown + between_steps(gl_FragCoord.xy) * divided, 1.0);
}

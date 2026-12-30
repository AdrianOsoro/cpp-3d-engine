#version 450
// From light to what a screen can show. Glass must be blended before this, so it comes last.
#extension GL_GOOGLE_include_directive : require
#include "tone.glsl"

layout(set = 2, binding = 0) uniform sampler2D light;
layout(set = 2, binding = 1) uniform sampler2D glow;
layout(set = 2, binding = 2) uniform sampler2D eye;  // one pixel, see eye.frag
layout(set = 3, binding = 0) uniform Finish { float exposure, astray, adapts; };  // astray: the share of the light that goes into the glow; adapts: whether there is an eye

layout(location = 0) in vec2 at;
layout(location = 0) out vec4 colour;

// A number of -0.5 to 0.5 for each pixel, spread as evenly as can be ("interleaved gradient noise", J. Jimenez).
float grain(vec2 pixel) {
    return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715)))) - 0.5;
}

void main() {
    vec3 bright = texelFetch(light, ivec2(gl_FragCoord.xy), 0).rgb;
    if (astray > 0.0) {
        bright = mix(bright, textureLod(glow, vec2(at.x, -at.y) * 0.5 + 0.5, 0.0).rgb, astray);
    }
    const vec3 shown = to_screen(bright, adapts > 0.0 ? exposure * texelFetch(eye, ivec2(0), 0).r : exposure);
    // A screen has 256 steps of each colour, too few for a clear sky: one would see bands. So pixels between two steps are divided
    // among both. The grain stays where it is from picture to picture, or the sky would seem to boil.
    colour = vec4(shown + grain(gl_FragCoord.xy) / 255.0, 1.0);
}

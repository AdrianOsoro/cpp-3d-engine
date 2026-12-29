#version 450
// Smooth edges out of one finished picture: where brightness changes, it mixes a little along the edge. Cheap, and it needs
// nothing but the colours, but what falls between two pixels, such as a far wire, stays broken.
layout(set = 2, binding = 0) uniform sampler2D picture;

layout(location = 0) in vec2 at;
layout(location = 0) out vec4 colour;

float bright(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

void main() {
    const vec2 pixel = 1.0 / vec2(textureSize(picture, 0)), here = gl_FragCoord.xy * pixel;
    const vec3 own = textureLod(picture, here, 0.0).rgb;
    const float a = bright(textureLod(picture, here + vec2(-0.5, -0.5) * pixel, 0.0).rgb), b = bright(textureLod(picture, here + vec2(0.5, -0.5) * pixel, 0.0).rgb),
                c = bright(textureLod(picture, here + vec2(-0.5, 0.5) * pixel, 0.0).rgb), d = bright(textureLod(picture, here + vec2(0.5, 0.5) * pixel, 0.0).rgb), m = bright(own);
    const float low = min(m, min(min(a, b), min(c, d))), high = max(m, max(max(a, b), max(c, d)));
    colour = vec4(own, 1.0);
    if (high - low < max(0.03, high * 0.1)) {
        return;
    }
    vec2 along = vec2(c + d - a - b, a + c - b - d);  // at right angles to where it gets brighter
    along /= max(min(abs(along.x), abs(along.y)), 1.0 / 128.0);
    along = clamp(along, -8.0, 8.0) * pixel;
    const vec3 near = 0.5 * (textureLod(picture, here - along / 6.0, 0.0).rgb + textureLod(picture, here + along / 6.0, 0.0).rgb);
    const vec3 wide = 0.5 * near + 0.25 * (textureLod(picture, here - along * 0.5, 0.0).rgb + textureLod(picture, here + along * 0.5, 0.0).rgb);
    const float w = bright(wide);
    colour.rgb = w < low || w > high ? near : wide;  // the wide mix has reached over the end of the edge
}

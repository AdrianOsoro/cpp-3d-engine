#version 450
// The sky, wherever nothing else is: the clear air, the sun itself, and clouds before both.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(set = 3, binding = 0) uniform Frames { Frame frame; };
#include "sky.glsl"
#include "clouds.glsl"
layout(set = 2, binding = 1) uniform sampler2D cloud_map;

layout(location = 0) in vec2 at;
layout(location = 0) out vec4 colour;

void main() {
    const vec3 direction = normalize(frame.forward.xyz + frame.right.xyz * (at.x * frame.right.w) + frame.up.xyz * (at.y * frame.up.w));
    vec3 light = sky_towards(direction);
    // The sun is a disc. It is really ten thousands of times as bright as paper; this is enough to be white and to glow. It is drawn a
    // little larger than the half degree it has, because without its blinding light it would look like a dot.
    // The angle comes from the distance between the two directions: near the sun a cosine changes too little to tell them apart.
    const float angle = length(direction - frame.to_sun.xyz);
    light += frame.sun_light.rgb * 150.0 * (1.0 - smoothstep(0.0070, 0.0085, angle));
    // None below the horizon, where the map would show the clouds above once more, as in a mirror. They fade over the last degree.
    const float above = smoothstep(0.0, 0.02, direction.y) * frame.shown.y;
    const vec4 cloud = textureLod(cloud_map, cloud_map_at(direction), 0.0) * vec4(2.0, 2.0, 0.0, 1.0) * above;
    colour = vec4(light * (1.0 - cloud.a) + frame.sun_light.rgb * cloud.r + (frame.sky_light[2].rgb + frame.sky_light[3].rgb) * cloud.g, 1.0);
}

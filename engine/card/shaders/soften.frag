#version 450
// Each point mixed with its neighbours, twice as much of itself as of those beside it. It takes the grain out of the map of the clouds.
layout(set = 2, binding = 0) uniform sampler2D picture;
layout(location = 0) in vec2 at;
layout(location = 0) out vec4 colour;

void main() {
    const vec2 pixel = 1.0 / vec2(textureSize(picture, 0)), here = gl_FragCoord.xy * pixel, half_way = 0.5 * pixel;
    colour = 0.25 * (textureLod(picture, here - half_way, 0.0) + textureLod(picture, here + half_way, 0.0) +
                     textureLod(picture, here + vec2(half_way.x, -half_way.y), 0.0) + textureLod(picture, here + vec2(-half_way.x, half_way.y), 0.0));
}

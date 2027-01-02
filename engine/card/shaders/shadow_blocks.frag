#version 450
// A small plan of a shadow map: for each block of its texels how near to the sun the nearest thing there is, and how near the farthest. So a point of the land
// learns with one look that there is nothing about that could throw a shadow onto it, or that everything does. See anything_far() in shadow.glsl.
layout(set = 2, binding = 0) uniform sampler2DArray maps;
layout(set = 3, binding = 0) uniform Which { ivec4 which; };  // the sheet with the map, and how many texels a block has each way
layout(location = 0) out vec2 nearest_and_farthest;

void main() {
    const ivec2 first = ivec2(gl_FragCoord.xy) * which.y;
    const vec2 size = vec2(textureSize(maps, 0).xy);
    float nearest = 1.0, farthest = 0.0;
    for (int y = 1; y < which.y; y += 2) {
        for (int x = 1; x < which.y; x += 2) {
            const vec4 four = textureGather(maps, vec3(vec2(first + ivec2(x, y)) / size, which.x));
            nearest = min(nearest, min(min(four.x, four.y), min(four.z, four.w)));
            farthest = max(farthest, max(max(four.x, four.y), max(four.z, four.w)));
        }
    }
    nearest_and_farthest = vec2(nearest, farthest);
}

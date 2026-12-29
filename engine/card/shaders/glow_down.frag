#version 450
// Half as large (from the full picture: a quarter), for the glow round what is very bright, see card/glow.cpp. And for the clouds that water mirrors.
layout(set = 2, binding = 0) uniform sampler2D larger;
layout(location = 0) in vec2 at;
layout(location = 0) out vec4 colour;

void main() {
    // Four looks between the pixels, each the mean of four of them: so all sixteen count, and no small light is missed. A lamp
    // that is only now and then seen would make its glow flicker while one walks.
    const vec2 pixel = 1.0 / vec2(textureSize(larger, 0));
    const vec2 middle = vec2(at.x, -at.y) * 0.5 + 0.5;
    colour = 0.25 * (textureLod(larger, middle + pixel * vec2(-1.0, -1.0), 0.0) + textureLod(larger, middle + pixel * vec2(1.0, -1.0), 0.0) +
                     textureLod(larger, middle + pixel * vec2(-1.0, 1.0), 0.0) + textureLod(larger, middle + pixel * vec2(1.0, 1.0), 0.0));
}

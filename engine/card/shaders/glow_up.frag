#version 450
// Twice as large again, softly, and mixed with what is there already. Doing this step by step gives a glow that is bright in its
// middle and reaches far, for the price of a few small pictures.
layout(set = 2, binding = 0) uniform sampler2D smaller;
layout(location = 0) in vec2 at;
layout(location = 0) out vec4 colour;

const float kWider = 0.55;  // how much of the light goes on to the wider glow

void main() {
    const vec2 pixel = 1.0 / vec2(textureSize(smaller, 0));
    const vec2 middle = vec2(at.x, -at.y) * 0.5 + 0.5;
    vec3 sum = 4.0 * textureLod(smaller, middle, 0.0).rgb;
    for (int side = -1; side <= 1; side += 2) {
        sum += 2.0 * textureLod(smaller, middle + pixel * vec2(side, 0.0), 0.0).rgb + 2.0 * textureLod(smaller, middle + pixel * vec2(0.0, side), 0.0).rgb;
        sum += textureLod(smaller, middle + pixel * vec2(side, 1.0), 0.0).rgb + textureLod(smaller, middle + pixel * vec2(side, -1.0), 0.0).rgb;
    }
    colour = vec4(sum / 16.0, kWider);
}

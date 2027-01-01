// What all panes have in common, whether cells, boxes or triangles make them. Define PANE before this: then surface.glsl counts both surfaces of a pane. Needs `frame`.
#include "light.glsl"

// How much a pane hides of what lies behind it. `clear`: of the light that gets in, so much goes on; the rest comes back in the colour of the glass.
// A little always, for what is mirrored is divided by it, see through_pane().
float hidden_by_pane(float clear, vec2 look, vec3 normal, vec3 from_eye) {
    vec3 mirrored, inside;
    back_from_around(vec3(1.0), vec2(look.x, 0.0), mirrored_at_once(look.x, max(dot(normal, -normalize(from_eye)), 1e-4)), mirrored, inside);
    return max(1.0 - clear * inside.x, 1.0 / 64.0);
}

// The card mixes: this times `hidden`, and what lies behind times 1 - hidden. What the pane mirrors must not grow fainter by that, so its light is divided before.
vec4 through_pane(vec3 light, float hidden, vec3 from_eye) { return vec4(hazy(light / hidden, from_eye), hidden); }

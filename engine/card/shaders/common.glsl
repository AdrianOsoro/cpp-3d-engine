// What all programs on the card share. Lengths are metres, counted from the eye.
layout(std140) uniform;

struct Frame {
    vec4 right;        // w: half the picture's width, one metre in front of the eye
    vec4 up;           // w: half its height
    vec4 forward;      // w: what is nearer than this is not drawn
    ivec4 eye_metres;  // the eye's place in the world, whole metres; w: 1 if what bends tightly mirrors softly, see shape_colour.glsl
    vec4 eye_rest;     // and what is left; w: by how much rectangles grow, in metres for each metre of depth
    // The light of the day, from view/daylight.hpp.
    vec4 to_sun;        // w: haze_metres
    vec4 sun_light;     // on a face that looks straight at the sun; w: how bright something is that glows by itself
    vec4 sky_light[6];  // on a face to each side: 0 east, 1 west, 2 up, 3 down, 4 south, 5 north; w of the first: see without_glitter(); of the second: whether varnish mirrors lamps
    vec4 shown;         // x: how much of the light finish.frag lets in, below 0 without the film of tone.glsl; y: how much of the clouds is there, while they fade in; z: how many lamps there are; w: another number from 0 to 1 in each picture
    vec4 clouds_see;    // what lights the clouds besides the sun; w: how many of the lamps have shadows, the last ones
    // The light that spreads from cell to cell, see cell_light.glsl.
    vec4 cells_low;     // where its box begins, from the eye; w: 1 if there is one
    vec4 cells_turn;    // where in the picture that corner lies
    vec4 cells_glow;    // the light of what glows, where its level is highest
    // The camera of the picture before, for mirror.glsl. As above, and old_eye: from the eye then to the eye now; w: 1 if that picture can be used.
    vec4 old_right, old_up, old_forward, old_eye;
    // Where the surroundings were taken, for surroundings.glsl: their box and that place, from the eye; w of the first: 1 if there are any.
    vec4 around_low, around_high, around_at;
    // The light that surfaces throw on each other, for probes.glsl. Where its first probe is, from the eye; w: probes for each metre, or 0 if there are none. How
    // many each way. Then the same of the coarse grid round it.
    vec4 probes_low, probes_size, wide_low, wide_size;
};

struct Puff {
    vec4 place;   // from the eye; w: how large
    vec4 streak;  // see Puff::along; w: how thick
    vec4 colour;  // w: kelvin
    vec4 shape;   // ragged, seed, changed
};

// To the right and up as the eye sees something there, both of length 1.
void puff_axes(vec3 middle, out vec3 right, out vec3 up) {
    const vec3 ahead = normalize(middle);
    right = normalize(cross(ahead, abs(ahead.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
    up = cross(right, ahead);
}

// What all programs on the card share. Lengths are metres, counted from the eye.
layout(std140) uniform;

struct Frame {
    vec4 right;        // w: half the picture's width, one metre in front of the eye
    vec4 up;           // w: half its height
    vec4 forward;      // w: what is nearer than this is not drawn
    ivec4 eye_metres;  // the eye's place in the world, whole metres
    vec4 eye_rest;     // and what is left; w: by how much rectangles grow, in metres for each metre of depth
    vec4 shift;        // xy: by how much the whole picture is shifted, for one that is 2 wide and high; 0 if nothing is smoothed over time
};

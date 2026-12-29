// What all programs on the card share. Lengths are metres, counted from the eye.
layout(std140) uniform;

struct Frame {
    vec4 right;        // w: half the picture's width, one metre in front of the eye
    vec4 up;           // w: half its height
    vec4 forward;      // w: what is nearer than this is not drawn
    ivec4 eye_metres;  // the eye's place in the world, whole metres; w: milliseconds, for what moves by itself
    vec4 eye_rest;     // and what is left; w: by how much rectangles grow, in metres for each metre of depth
    // The light of the day, from view/daylight.hpp.
    vec4 to_sun;        // w: haze_metres
    vec4 sun_light;     // on a face that looks straight at the sun; w: how bright something is that glows by itself
    vec4 sky_light[6];  // on a face to each side: 0 east, 1 west, 2 up, 3 down, 4 south, 5 north
};

// The fourth number of a material is its opacity and twice its kind.
const int kMatt = 0, kGlows = 1, kWater = 2, kPane = 3;
int kind_of(vec4 material) { return int(material.a * 0.5); }
float opacity_of(vec4 material) { return material.a - 2.0 * float(kind_of(material)); }

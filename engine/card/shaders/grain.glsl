#ifndef GRAIN
#define GRAIN
// A number from 0 to 1 for each pixel, evenly spread and as unlike its neighbours as can be: "interleaved gradient noise" of J. Jimenez, "Next generation
// post processing in Call of Duty: Advanced Warfare", 2014.
float grain(vec2 pixel) { return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715)))); }

// What to add to a colour before it is cut to one of 256 steps, or a clear sky would show bands: pixels between two steps are divided among both. Each of the
// three colours goes over its step in other pixels than the others, so that together they are less rough. The grain is a
// little wider than a step, or a colour just on one would be left as a smooth patch among rough ones. It stays where it is from picture to picture, or
// the sky would seem to boil.
vec3 between_steps(vec2 pixel) { return (fract(grain(pixel) + vec3(0.0, 1.0, 2.0) / 3.0) - 0.5) * 1.2 / 255.0; }
#endif

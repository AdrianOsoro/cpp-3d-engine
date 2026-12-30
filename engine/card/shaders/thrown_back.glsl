// A wall that hides the sky from a point sends it some light instead, the more the paler it is: so a white corner is hardly darker
// than a white floor, and a black one is much darker. `open` is how much is not hidden, `colour` how much of the light the material
// throws back. Near things are mostly of one material, so its own colour stands for all. The curve was fitted to pictures in which
// light went from wall to wall three times: Jimenez, Wu, Pesce and Jarabo, "Practical Realtime Strategies for Accurate Indirect
// Occlusion" (2016), equation 10; max() is from their talk of the same year. corners.cpp does the same.
vec3 with_light_thrown_back(float open, vec3 colour) {
    const vec3 a = 2.0404 * colour - 0.3324, b = -4.7951 * colour + 0.6417, c = 2.7552 * colour + 0.6903;
    return clamp(((open * a + b) * open + c) * open, open, 1.0);  // their numbers are rounded: for white they reach 1.0001
}

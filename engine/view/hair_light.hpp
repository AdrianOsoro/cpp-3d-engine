// How hair throws light back. card/shaders/hair_light.glsl does the same sums on the card, and hair_light_test holds both against each other and against
// rays through a cylinder of glass.
//
// A hair is a cylinder of coloured glass with scales that lean. Light leaves it in three ways (Marschner and others, "Light Scattering from Human Hair
// Fibers", 2003), each brightest in a cone round the hair:
//   mirrored   from the surface: white, towards the root
//   through    in at the front and out at the back, twice bent: coloured, bright when the light stands behind the hair
//   returned   in, mirrored at the back and out at the front: coloured twice as much, towards the tip: the second, coloured gleam
// Round the hair the first two are those of a smooth cylinder exactly, which takes no table. Of the third, which such a cylinder gathers in two sharp
// lines, one wide lobe is kept, and all light that is mirrored inside more often counts to it.
// Scales that lean send light from a flat angle to one that is flatter still or less so, and then no sum can be exact both ways: what comes in evenly to
// come out evenly, and eye and light to be exchanged. What the three lobes lose by that comes back spread wide, with the returned light.
// The split into lobes and the idea to give light among many hairs a term of its own are from Karis, "Physically Based
// Hair Shading in Unreal", 2016; the numbers are our own, fitted by `hair_light_test fit`.
#pragma once

#include "engine/base/maths.hpp"

namespace engine {

struct Hair {
    float red = 0.3F, green = 0.17F, blue = 0.09F;  // what is left of light that has gone twice through the middle of a hair; about what a thick lock looks like
    float rough = 0.12F;                            // radians by which the white gleam is spread along the hair: 0.08 sleek, 0.3 dry
    float tilt = 0.05F;                             // radians by which the scales lean: about 3 degrees in people, 0 in threads
};

// The part of the sun's light that goes on to the eye, for each colour, as in surface.hpp: 1 is what a white, dull face straight before the sun shows. It
// includes how slantwise the light meets the hair. All directions have the length 1; `along` points to the tip, the others away from the hair.
struct HairLobes {
    Vec3 mirrored, through, returned;
};
HairLobes hair_lobes(const Hair& hair, Vec3 along, Vec3 to_eye, Vec3 to_light);

// The same for a hair among others.
struct AmongHair {
    Vec3 outward;        // away from the head, length 1
    float thick = 1;     // 0 a hair by itself, 1 in the middle of thick hair
    float reached = 1;   // how much of the light comes here past the other hairs. What walls and hats hide is taken off afterwards, for it does not scatter
};
Vec3 back_from_hair(const Hair& hair, const AmongHair& among, Vec3 along, Vec3 to_eye, Vec3 to_light);

}  // namespace engine

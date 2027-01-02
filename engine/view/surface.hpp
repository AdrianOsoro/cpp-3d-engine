// How a surface throws light back, from what it is made of: its colour, how rough it is, and whether it is metal. Blocks, models and
// shapes all use this one way, so that they fit together under the same light. shaders/surface.glsl does the same sums on the card;
// card_test compares the two, and surface_test compares this with the exact sums.
//
// What is not metal sends part of the light back at its surface, like varnish, 4 in 100 straight on and more the flatter one looks.
// The rest goes in and comes out in all directions with the material's colour. Metal has only the first, and that has the metal's colour.
// The surface is thought of as many tiny mirrors: how they are spread is called GGX, how they hide each other Smith (Heitz, "Understanding
// the Masking-Shadowing Function", 2014), how much each mirrors Schlick. glTF describes
// materials for just these sums. Nothing is lost between the tiny mirrors: a white thing gives back all that it gets, rough or smooth.
#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/view/lit_cells.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/material.hpp"
#include "engine/view/straight_on.hpp"

namespace engine {

// The part of the sun's light that goes on to the eye, for each colour; it includes how slantwise the light arrives. 1 is what a white,
// dull face straight before the sun shows, as in Daylight::sun_light. All directions have length 1 and point away from the surface.
// `mirrors`: for a surface that mirrors otherwise than nearly all do.
Vec3 back_from_sun(const Material& material, Vec3 normal, Vec3 to_eye, Vec3 to_sun, const StraightOn& mirrors = {});
// What it does with light that comes evenly from everywhere. `across`: the cosine between the normal and the eye.
struct FromAround {
    Vec3 mirrored, inside;  // to the eye: from the surface itself, and from what is under it
};
FromAround back_from_around(const Material& material, float across, const StraightOn& mirrors = {});

// What the card reads for the same sums: of light from everywhere, what white metal does not mirror at once, and what it mirrors only because of the flat angle;
// then both on average over all directions. A row for each roughness from 0 to 1, and along it the root of the cosine between the normal and the eye.
inline constexpr std::size_t kMirrorTable = 32;
std::vector<std::array<float, 4>> mirror_table();

// All light that a point in the sun sends to the eye. `open`: how much of the light from around reaches it, 1 in the open.
Vec3 thrown_back(const Daylight& day, const Material& material, Vec3 normal, Vec3 from_eye, float open, const Reaches& reaches = {});

}  // namespace engine

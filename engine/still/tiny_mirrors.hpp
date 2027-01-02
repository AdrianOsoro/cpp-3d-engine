// A surface as many tiny mirrors: how they are spread (GGX), how they hide each other (Smith, with heights), which of them an eye sees, and how much all of them
// send back. view/surface.hpp has the same model, and two fitted curves for the last; here it is a table, summed up once when the program first asks.
//
// Everything is seen from the surface: z is its normal. `even` is how rough it is, squared.
#pragma once

#include <array>
#include <cstddef>

#include "engine/base/maths.hpp"

namespace engine::still {

// Smoother than this it is a mirror for every eye: what comes from one direction leaves within a fiftieth of a degree. So sharp mirrors need no sums of their own.
inline constexpr float kSmoothest = 0.02F;

struct TinyMirrors {
    float even;
    explicit TinyMirrors(float rough);

    float spread(Vec3 half_way) const;                // how many of them look there, for a whole sphere
    float seen(float across) const;                   // how many of those that look to an eye it sees, from 0 to 1. `across`: the cosine to it
    float hidden(float across, float along) const;    // what is left of both ways, divided by 4 times both cosines
    // One of those that the eye sees, as often as it sees them: J. Dupuy and A. Benyoub, "Sampling Visible GGX Normals with Spherical Caps" (2023).
    Vec3 one_of(Vec3 to_eye, std::array<float, 2> chance) const;
    // How likely sample ways are that are thrown back by such a mirror, for a whole sphere.
    float chance(Vec3 to_eye, Vec3 half_way) const { return spread(half_way) * seen(to_eye.z) / (4 * to_eye.z); }
};

struct AllMirrored {  // of light that comes evenly from everywhere, what white metal sends to the eye with a single reflection
    float whole = 1, flat = 0;  // `flat`: the part that is there only because of the flat angle
    Vec3 of(Vec3 straight, Vec3 at_edge) const { return straight * (whole - flat) + at_edge * flat; }
};
AllMirrored all_mirrored(float rough, float across);
AllMirrored all_mirrored(float rough);  // the mean over all eyes, each as often as the surface is turned to it

constexpr float flatter(float cosine) {  // C. Schlick's curve: 0 straight on, 1 along the surface
    const float x = cosine < 1 ? 1 - cosine : 0, x2 = x * x;
    return x2 * x2 * x;
}

}  // namespace engine::still

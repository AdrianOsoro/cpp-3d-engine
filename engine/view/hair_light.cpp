#include "engine/view/hair_light.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace engine {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kBends = 1.55F;    // how much hair bends light ("index of refraction")
constexpr float kStraight = (kBends - 1) * (kBends - 1) / ((kBends + 1) * (kBends + 1));  // mirrored of light that comes straight on

constexpr float kShortest = 0.02F;  // the cosine at which hairs are seen from their end: nothing is divided by less

// Curves over x, the cosine of half the angle between the cones of the light and of the eye: 1 when both stand square to the hair.
struct Curve {
    float a, b, c, d, e;
    float at(float x) const { return a + x * (b + x * (c + x * (d + x * e))); }
};
constexpr Curve kMirrored{0.9917F, -3.6230F, 5.7553F, -4.3082F, 1.2555F};  // of all light that meets a white hair, how much is mirrored,
constexpr Curve kThrough{-0.1549F, 2.6276F, -1.3242F, -1.3999F, 1.1290F};   // and how much goes through. The rest counts as returned, so nothing is lost
constexpr Curve kWide{0.7455F, -0.2791F, -2.6874F, 2.8051F, -0.5274F};      // how far round the hair the returned light spreads: the mean of 2 (1 - cosine)

// Which way each lobe leans for each radian by which the scales do, towards the tip. A mirror turns light by twice its own angle; a prism, which the
// scales on both sides are, by its angle times (bends - 1); and light that is mirrored at the back meets both.
constexpr float kLeansMirrored = -2, kLeansThrough = 2 * (kBends - 1), kLeansReturned = 4 * kBends - 2;
constexpr float kLostMirrored = 0.07F, kLostThrough = 0.87F, kLostReturned = 0.06F;  // how much light is in each, straight on: that much of it can be lost by leaning

float mirrors(float cosine) {
    const float x = 1 - std::clamp(cosine, 0.0F, 1.0F), x2 = x * x;
    return kStraight + (1 - kStraight) * x2 * x2 * x;
}
Vec3 power(Vec3 v, float by) { return {std::pow(v.x, by), std::pow(v.y, by), std::pow(v.z, by)}; }
Vec3 colour_of(const Hair& h) {
    const auto some = [](float c) { return std::clamp(c, 1e-4F, 1.0F); };
    return {some(h.red), some(h.green), some(h.blue)};
}

// One lobe along the hair: how much light goes to the eye for each radian, by how far the sum of both angles is from where the lobe looks to. `slope`: the
// tangents of both angles; where light and eye look along the hair each lobe has to fade, or it would throw back more than it gets.
float along_hair(float sum, float leans, float wide, float slope_eye, float slope_light) {
    const float off = (sum - 2 * std::sin(leans / 2)) / wide;
    const auto fades = [&](float slope) {
        const float flat = slope * wide, flat2 = flat * flat;
        return 1 / ((1 + std::max(slope * leans, 0.0F)) * (1 + 0.3F * flat2 * flat2));
    };
    return std::exp(-off * off / 2) / (wide * std::sqrt(2 * kPi)) * fades(slope_eye) * fades(slope_light);
}
// What the lobes lose at this angle because the scales lean, for each radian by which they do.
float lost(float slope, float cosine, float tilt) {
    const auto of = [&](float much, float leans) {
        const float back = std::max(-slope * leans, 0.0F);
        return 2 * much * back / (1 + tilt * back);
    };
    return (of(kLostMirrored, kLeansMirrored) + of(kLostThrough, kLeansThrough) + of(kLostReturned, kLeansReturned)) * std::min(cosine / 0.25F, 1.0F);
}

}  // namespace

HairLobes hair_lobes(const Hair& hair, Vec3 along, Vec3 to_eye, Vec3 to_light) {
    const float rough = std::clamp(hair.rough, 0.03F, 0.5F), tilt = std::clamp(hair.tilt, 0.0F, 0.15F);
    const Vec3 colour = colour_of(hair);
    // Angles from the plane that stands square to the hair, towards its tip.
    const float sine_eye = std::clamp(dot(along, to_eye), -1.0F, 1.0F), sine_light = std::clamp(dot(along, to_light), -1.0F, 1.0F);
    const float cosine_eye = std::max(std::sqrt(1 - sine_eye * sine_eye), kShortest), cosine_light = std::max(std::sqrt(1 - sine_light * sine_light), kShortest);
    const float half = std::sqrt(std::max(0.5F + 0.5F * (cosine_eye * cosine_light + sine_eye * sine_light), 1e-4F));  // the cosine of half the difference
    const float sum = (sine_eye + sine_light) / half;  // twice the sine of half the sum
    const float slope_eye = sine_eye / cosine_eye, slope_light = sine_light / cosine_light;
    // Round the hair: 0 when eye and light stand on the same side. Cosine and sine of half that angle.
    const float round = std::clamp((dot(to_eye, to_light) - sine_eye * sine_light) / (cosine_eye * cosine_light), -1.0F, 1.0F);
    const float near = std::sqrt(0.5F + 0.5F * round), opposite = std::sqrt(0.5F - 0.5F * round);
    // Seen along its length a slanted cylinder bends light more (Bravais), and light goes a longer way through it.
    const float bends = std::sqrt((kBends * kBends - 1) / (half * half) + 1), in_glass = std::sqrt(1 - (1 - half * half) / (kBends * kBends));

    const float mirrored_round = near / 4 * mirrors(half * near);

    // Of light that goes through exactly one ray comes out in this direction: it bends by the same angle going in and coming out, and that says where it went.
    const float turn = near / (bends - opposite), cosine_in = 1 / std::sqrt(1 + turn * turn), sine_in = turn * cosine_in;
    const float cosine_out = cosine_in * opposite - sine_in * near;  // of the angle at which it met the hair; below 0 there is no such ray
    float through_round = 0;
    if (cosine_out > 1e-3F) {
        const float passes = 1 - mirrors(half * cosine_out);
        through_round = passes * passes / (4 * (1 / cosine_out - 1 / (bends * cosine_in)));
    }
    const Vec3 through_colour = power(colour, cosine_in / (2 * in_glass));

    const float mirrored_all = kMirrored.at(half), through_all = kThrough.at(half), returned_all = std::max(1 - mirrored_all - through_all, 0.0F);
    const float narrow = 1 / (std::max(kWide.at(half), 0.01F) + 4 * rough * rough);  // what is rough along the hair is so round it as well
    const float returned_round = returned_all * std::exp(narrow * (round - 1)) * std::sqrt(narrow / (2 * kPi)) / (1 + 0.125F / narrow + 0.0703F / (narrow * narrow));
    const Vec3 returned_colour = power(colour, 0.93F / in_glass);

    const float by = kPi / cosine_eye;
    const float wide = tilt * lost(slope_eye, cosine_eye, tilt) * lost(slope_light, cosine_light, tilt) * (0.755F + 1.34F * tilt) * cosine_light / 2;
    const float mirrored = by * mirrored_round * along_hair(sum, kLeansMirrored * tilt, rough, slope_eye, slope_light);
    const float through = by * through_round * along_hair(sum, kLeansThrough * tilt, rough / 2, slope_eye, slope_light);
    const float returned = by * returned_round * along_hair(sum, kLeansReturned * tilt, rough * 2, slope_eye, slope_light) + wide;
    return {{mirrored, mirrored, mirrored}, through_colour * through, returned_colour * returned};
}

Vec3 back_from_hair(const Hair& hair, const AmongHair& among, Vec3 along, Vec3 to_eye, Vec3 to_light) {
    const HairLobes lobes = hair_lobes(hair, along, to_eye, to_light);
    const float thick = std::clamp(among.thick, 0.0F, 1.0F), reached = std::clamp(among.reached, 0.0F, 1.0F);
    // In thick hair half of what goes through one hair meets the next ones and wanders about; so does all that did not get here straight. It comes from
    // the lit side of the head, evenly to all sides, and the more hairs it has met the stronger is its colour.
    const Vec3 straight = (lobes.mirrored + lobes.returned + lobes.through * (1 - thick / 2)) * reached;
    const float sine_eye = std::min(std::abs(dot(along, to_eye)), 1.0F), cosine_eye = std::sqrt(1 - sine_eye * sine_eye);
    const float leans = kLeansThrough * std::clamp(hair.tilt, 0.0F, 0.15F), faded = 1 / (1 + leans * sine_eye / std::max(cosine_eye, kShortest));  // as the lobe itself
    const float goes_through = std::max(kThrough.at(cosine_eye), 0.0F) * faded;
    const float wanders = thick * (1 + dot(among.outward, to_light)) * (1 - reached + reached * goes_through / 2) / 4;
    return straight + power(colour_of(hair), 2 - reached) * wanders;
}

}  // namespace engine

// Sounds that are computed, not recorded. What is struck rings in a few tones that die away ("modal synthesis"): which tones, and how soon, is what makes
// one hear wood, stone or iron. The same numbers give the same sound, on every run.
#pragma once

#include <array>
#include <cstdint>

#include "engine/sound/sound.hpp"

namespace engine {

struct Rings {
    std::array<float, 6> tones{};    // times the lowest one
    std::array<float, 6> seconds{};  // until each is 60 dB quieter
    std::array<float, 6> loud{};
    float hertz = 200;               // the lowest one, of a thing of about 30 cm
    float knock = 0.5F;              // of the noise at the very beginning
    float knock_seconds = 0.004F;
};
// A plank or bar that is free at both ends has tones 1 : 2.76 : 5.4 : 8.93 times its lowest. In wood they are gone at once, in iron they stay.
inline constexpr Rings kWoodRings{.tones = {1, 2.76F, 5.4F, 8.93F}, .seconds = {0.16F, 0.1F, 0.06F, 0.04F}, .loud = {1, 0.55F, 0.35F, 0.2F}, .hertz = 210, .knock = 0.5F, .knock_seconds = 0.005F};
inline constexpr Rings kStoneRings{.tones = {1, 1.83F, 2.9F, 4.7F, 7.1F}, .seconds = {0.06F, 0.05F, 0.035F, 0.025F, 0.02F}, .loud = {1, 0.8F, 0.7F, 0.5F, 0.4F}, .hertz = 420, .knock = 0.9F, .knock_seconds = 0.004F};
inline constexpr Rings kIronRings{.tones = {1, 2.76F, 5.4F, 8.93F, 13.34F, 18.64F}, .seconds = {1.6F, 1.2F, 0.8F, 0.5F, 0.3F, 0.2F}, .loud = {0.6F, 0.8F, 0.6F, 0.45F, 0.3F, 0.2F}, .hertz = 340, .knock = 0.4F, .knock_seconds = 0.002F};
inline constexpr Rings kSoftRings{.tones = {1, 1.6F}, .seconds = {0.09F, 0.06F}, .loud = {1, 0.4F}, .hertz = 90, .knock = 0.25F, .knock_seconds = 0.012F};  // a person, grass, a sack

Sound struck(const Rings& rings, std::uint32_t seed);  // loudest number: 0.9
Sound bang(std::uint32_t seed);                        // an explosion: a crack, then a long low roar
Sound motor(std::uint32_t seed);                       // goes round without a seam: a small engine of four cylinders at 1,500 turns a minute

Sound squeal(std::uint32_t seed);                      // of a tyre that slides on a dry road, without a seam

}  // namespace engine

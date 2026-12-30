// Smoke, fire, dust and sparks: soft round clouds without an edge that lie over one another. A chimney, a camp fire or an explosion is some dozens
// of them, which the game moves as it likes. blast.hpp has an explosion ready made.
#pragma once

#include <span>
#include <vector>

#include "engine/base/maths.hpp"

namespace engine {

struct Puff {
    Place at;
    float size = 1;                   // metres from the middle to where nothing is left
    Vec3 along{};                     // if not nothing it is no ball but a streak, so long from the middle to each end: for sparks
    Vec3 colour{0.5F, 0.5F, 0.5F};    // how much light it throws back: 0.05 is soot, 0.8 steam
    float thick = 1;                  // through its middle this much is hidden: 1 is two thirds, 3 nearly all
    float kelvin = 0;                 // how hot. From about 900 on it glows, first dark red, then orange, and white at 2500
    float ragged = 0.7F;              // 0: smooth as a ball, 1: torn like a cloud
    float seed = 0;                   // each number has its own shape
    float changed = 0;                // let this grow with time, and the shape rolls over slowly
};

// What soot of that heat sends out, in the measure of Daylight::sun_light. The colour is Planck's law; the brightness is pressed together, for in
// truth each 100 degrees make it a few times brighter, and no screen could show the hot and the cooler parts in one picture. It is pressed for each
// colour by itself, as in a film: red is full first, then green, and so what is hotter turns from red to orange, yellow and white, as everyone knows
// fire from pictures. shaders/puff.frag has the same.
Vec3 glow_of(float kelvin);

// One small picture with depth that repeats in every direction, from which the card makes the shape of all puffs: `kPuffNoise` texels each way, two
// bytes for each. The first: heaps of round lumps, like a cauliflower. The second: soft hills without a pattern.
inline constexpr int kPuffNoise = 32;
std::vector<unsigned char> puff_noise();

}  // namespace engine

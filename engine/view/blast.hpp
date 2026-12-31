// How an explosion looks: a flash, a ball of fire that cools to smoke while it rises, dust that is swept over the ground, burning pieces that draw
// smoke behind them, and sparks. It only shows something; what it does to bodies is rigid/effects/explosion.hpp.
#pragma once

#include <cstdint>
#include <vector>

#include "engine/view/lamps.hpp"
#include "engine/view/puff.hpp"

namespace engine {

struct Blast {
    Place at;                 // on the ground, or a little above it
    // 1: the fire is about 3 m wide, as of a hand grenade in a film. 3: a car. It goes with the cube root of how much explosive there is: eight times
    // as much makes a cloud twice as wide, twice as thick to look through, and it hangs in the air 1.4 times as long.
    float size = 1;
    std::uint32_t seed = 1;   // two with the same one look the same
    Vec3 dust{0.42F, 0.37F, 0.3F};  // the colour of the ground. All 0: no dust, as in the air or on water
};

float blast_lasts(const Blast& blast);  // seconds until nothing is to be seen any more

// Adds what is to be seen of it so many seconds after it went off. It is worked out anew each time and nothing is kept, so it may as well run
// backwards or be frozen.
void show_blast(const Blast& blast, float seconds, std::vector<Puff>& puffs, std::vector<Lamp>& lamps);

}  // namespace engine

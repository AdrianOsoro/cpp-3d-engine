// The end of a bathing beach where dogs run free: a low fence of driftwood towards the bathers, open to the water.
#pragma once

#include <optional>

#include "country/resort.hpp"

// In the resort's own grid; both ends included. The fence stands at `fence`, one step outside.
struct DogBeach {
    int u0, v0, u1, v1;
    int fence;
    int gate;  // the v of its first step; it is two wide
};

inline constexpr int kDogBeachY = sea_level + 2;  // the sand; feet are one higher

// Nothing in a winter harbour, nor where there is no end free of games.
std::optional<DogBeach> dog_beach_in(const Resort& resort);

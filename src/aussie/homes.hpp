// Australian houses with their gardens: everything between the footpath and the back fence.
#pragma once

#include "aussie/kit.hpp"

namespace aussie {

enum class Style : unsigned char {
    veneer,        // brick veneer of the sixties to eighties, tiled hip roof
    weatherboard,  // timber cottage on stumps, iron roof, verandah
    bungalow,      // Californian bungalow: wide low gables, stout piers
    federation,    // red brick, steep roof, tall chimney, timber lace
    townhouse,     // two storeys, render and dark cladding
};

// The size of a block of land: the street runs along its front, at u = 0.
inline constexpr int kFrontage = 20, kLotDepth = 34;

struct Yard {
    bool fence_right = true;  // each block has the fence on its left; the last one closes the row
    bool fence_back = true;
    bool pool = false;
};
// The driveway lies at v = 1 to 3 from the left, or from the right if flipped; streets need to know, for the kerb.
void build_home(const Plot& plot, Style style, bool flipped, const Yard& yard, Rng rng);
inline constexpr int kDriveFrom = 1, kDriveTo = 3;

// A row of Victorian terraces, each 7 wide, with iron lace on the balconies. `depth` includes the courtyards.
inline constexpr int kTerrace = 7;
void build_terraces(const Plot& plot, int count, int depth, Rng rng);

}  // namespace aussie

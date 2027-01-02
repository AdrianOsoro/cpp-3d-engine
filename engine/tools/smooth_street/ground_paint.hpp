// The ground where people walk, painted once for each place and not as one picture that comes again: asphalt with repairs, seams, cracks and the tracks of tyres, worn lines, old
// concrete between rails, slabs of bluestone that all differ, gum, oil and dust. What it is painted from are scanned surfaces; where things lie is by rule and chance.
#pragma once

#include <vector>

#include "engine/tools/smooth_street/land.hpp"
#include "engine/tools/smooth_street/scans.hpp"

namespace street {

struct GroundPicture {
    int tile = 0;             // of the ground, see Land
    engine::Image colour;
    engine::NumberImage arm;  // shade, rough, metal
};
// Of the tiles round the crossing, the nearest the finest. Empty without scans.
std::vector<GroundPicture> paint_ground(const Land& land, const Scans& scans);
bool is_painted(int tile);    // whether paint_ground() does this one

}  // namespace street

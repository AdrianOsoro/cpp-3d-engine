// The whole street: everything that stands in it, as shapes sorted by what they are made of. Nothing here knows a graphics card.
#pragma once

#include <string>
#include <vector>

#include "engine/base/rotation.hpp"
#include "engine/tools/smooth_street/land.hpp"
#include "engine/tools/smooth_street/map_cut.hpp"
#include "engine/tools/smooth_street/solid.hpp"
#include "engine/view/lamps.hpp"
#include "engine/view/water.hpp"

namespace street {

struct Built {  // stands once, at its true place
    std::string name;
    Solid solid;
    bool casts = true;  // flat ground throws no shadow that anybody sees
};
struct Stand {
    Vec3 at;
    float turn = 0;  // radians, to the left
    float size = 1;
};
struct Stamp {  // stands many times
    std::string name;
    Solid solid;
    std::vector<Stand> stands;
    bool casts = true;
};
struct Town {
    std::vector<Built> built;
    std::vector<Stamp> stamps;
    std::vector<engine::Lamp> lamps;  // that light what is round them in the evening
    std::vector<engine::WaterSurface> river;
};
Town build_town(const MapCut& cut);

// Its parts. Each is given the ground, and the slices that are its own.
using Slices = std::vector<const Slice*>;
void build_plain_houses(Town& to, const MapCut& cut, const Land& land);
void build_cathedral(Town& to);
void build_corner_house(Town& to);
void build_square(Town& to, const MapCut& cut, const Land& land);
void build_bridge(Town& to);
void build_tramway(Town& to, const Land& land);
void build_bollards(Town& to, const MapCut& cut, const Land& land);

}  // namespace street

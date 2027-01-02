// The whole street: everything that stands in it, as shapes sorted by what they are made of. Nothing here knows a graphics card.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "engine/base/rotation.hpp"
#include "engine/tools/smooth_street/crowd.hpp"
#include "engine/tools/smooth_street/ground_paint.hpp"
#include "engine/tools/smooth_street/land.hpp"
#include "engine/tools/smooth_street/map_cut.hpp"
#include "engine/tools/smooth_street/solid.hpp"
#include "engine/view/lamps.hpp"
#include "engine/view/shape_levels.hpp"
#include "engine/view/water.hpp"

namespace street {

struct Built {  // stands once, at its true place
    std::string name;
    Solid solid;
    bool casts = true;  // flat ground throws no shadow that anybody sees
    int tile = -1;      // of the ground: which picture of its own it has, if there is one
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
    std::map<Stuff, engine::ShapeLevels> levels{};  // simpler ones for far away, of all its stuffs or of none; of none: they are found when it is kept
};
struct Parked {  // a car at the kerb
    Vec3 at;             // on the road, under its middle
    float turn = 0;      // radians, to the left; 0: it looks to the north
    float kind = 0, paint = 0;  // 0 to 1: which of those that there are
};
struct Town {
    std::vector<Built> built;
    std::vector<Stamp> stamps;
    std::vector<engine::Lamp> lamps;  // that light what is round them in the evening
    std::vector<engine::WaterSurface> river;
    std::vector<Parked> parked;
    std::vector<GroundPicture> ground;
    std::vector<Passer> people;
};
// Without scans its ground is painted with a few pictures that come again.
Town build_town(const MapCut& cut, const Scans* scans = nullptr);

// Its parts. Each is given the ground, and the slices that are its own.
using Slices = std::vector<const Slice*>;
inline constexpr double kHousesTo = 400;  // metres from the crossing: farther houses are only prisms
inline constexpr std::array<std::int64_t, 2> kOwnBridges{802351, 817391};  // Princes Bridge has a file of its own
void build_plain_houses(Town& to, const MapCut& cut, const Land& land);
void build_outskirts(Town& to, const MapCut& cut, const Land& land);
void build_cathedral(Town& to);
void build_corner_house(Town& to);
void build_square(Town& to, const MapCut& cut, const Land& land);
void build_bridge(Town& to);
void build_tramway(Town& to, const Land& land);
void build_trams(Town& to, const Land& land);
void build_bollards(Town& to, const MapCut& cut, const Land& land);

void build_trees(Town& to, const MapCut& cut, const Land& land);
void build_furniture(Town& to, const MapCut& cut, const Land& land);
void build_bicycles(Town& to);                      // at the rails that stand there already
void build_pigeons(Town& to, const Land& land);    // where nobody treads on them: after the people
void build_parking(Town& to, const Land& land);

}  // namespace street

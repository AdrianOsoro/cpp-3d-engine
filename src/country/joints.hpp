// Every place where roads for vehicles meet on the level: what kind of junction it is, and which roads give way.
#pragma once

#include <memory>
#include <vector>

#include "country/atlas.hpp"

enum class JointKind : std::uint8_t { bend, tee, fork, crossroads, roundabout };

// One road leading away from a junction. A road that runs through has two of these.
struct JointArm {
    std::shared_ptr<const Highway> road;
    std::size_t point;      // where on that road the junction lies
    int way;                // 1 if the road leads away towards its last point, otherwise -1
    double out_x, out_z;    // unit vector away from the junction
    bool gives_way;
    double stop;            // blocks along the road from the junction to the line where traffic waits, clear of the other roads
    double half;            // half of the carriageway
};

struct Joint {
    double x, z, height;
    JointKind kind;
    std::vector<JointArm> arms;
    double reach;  // everything that belongs to it lies within this distance
};

constexpr double kIsland = 2.6;  // radius of a village roundabout's low middle, which long vehicles may drive over

// All that touch the region, the same from whichever side they are asked for.
std::vector<Joint> joints_in(const Atlas& atlas, int region_x, int region_z);

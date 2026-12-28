// Everything on and beside a railway's two main tracks between its stations, and the numbers a moving train needs.
#pragma once

#include <vector>

#include "country/roads.hpp"

// Traffic keeps to the left. Road crossings here read this; it should give way to the one constant in atlas.hpp.
inline constexpr int kDrivingSide = -1;  // 1 would be the right

// Where a paved road crosses a railway on the level. The world holds the posts, lights and lines on the road, but not the
// bars, so whatever moves the trains can lower and lift them.
struct LevelCrossing {
    double x, z;            // where the two middle lines meet
    int height;             // of the ballast's and the road's top block; the deck over it is half a block higher
    std::size_t rail_point, road_point;  // the nearest points of each
    struct Bar {
        int x, y, z;                  // the block it turns in, on top of its post
        double across_x, across_z;    // unit vector from there over the lane, when it is down
        int length;                   // blocks, over the lane that arrives
    };
    Bar bars[2];
};
std::vector<LevelCrossing> level_crossings(const Highway& rails, const Highway& road);

// Tracks, wires, masts, signals, posts, huts and crossings. The stations draw their own, see terminus.hpp.
void build_trackside(World& world, const Atlas& atlas, const Map<float>& height, const RoadLayers& layers);

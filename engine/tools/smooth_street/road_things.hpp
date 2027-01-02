// What is let into the ground: covers of shafts, drains at the kerb, studs for those who feel their way with a stick; and the lines painted on it.
#pragma once

#include <vector>

#include "engine/tools/smooth_street/land.hpp"

namespace street {

struct Town;
struct PaintedLine {
    Point from, into;
    double half = 0.06;
    bool yellow = false;
};
std::vector<PaintedLine> painted_lines(const Land& land);

struct ShaftCover {  // of a shaft, or a drain
    Point at;
    double half = 0.33;
    bool round = true;
};
std::vector<ShaftCover> covers_in(const Land& land);
void build_road_things(Town& to, const Land& land);

}  // namespace street

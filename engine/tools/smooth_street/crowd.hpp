// Where people walk, wait and talk round the crossing: straight ways along the footpaths and over the road where it is marked for it, clear of whatever stands there and of each
// other. They know no rules of traffic, and this only says who is where at a moment; what they look like is for folk.cpp.
#pragma once

#include <cstdint>
#include <vector>

#include "engine/tools/smooth_street/map_cut.hpp"
#include "engine/tools/smooth_street/poses.hpp"
#include "engine/tools/smooth_street/solid.hpp"

namespace street {

class Land;
struct Town;

struct Passer {                   // one of them
    Point from, into;             // if both are the same, they stand there
    Point back{};                 // how far beside the way there the way back lies
    float faces = 0;              // radians to the left from north, for who stands
    float pace = 1.3F;            // metres a second
    float gone = 0;               // metres of the way there and back, at the beginning
    std::uint32_t seed = 0;
    Doing doing = Doing::nothing;  // besides
    std::vector<float> heights;   // of the ground all the way there and back, evenly apart
    bool walks() const { return length(into - from) > 0.01; }
    double whole() const { return 2 * (length(into - from) + length(back)); }
};
struct Stance {
    Vec3 at;                      // of the feet
    float turn = 0;
};
bool is_where_one_crosses(Point at);  // the road, and the kerb before it
inline constexpr double kClearFor = 40;  // seconds from the beginning in which nobody walks through another

Stance stance_of(const Passer& one, double seconds);  // they walk to the end of their way, to the side, and back again
std::vector<Passer> find_passers(const Town& town, const MapCut& cut, const Land& land, int most);

}  // namespace street

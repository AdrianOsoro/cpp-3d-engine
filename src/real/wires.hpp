// Wires overhead: over tracks, between the towers of power lines, and along streets.
#pragma once

#include <array>
#include <cmath>
#include <map>

#include "core/world.hpp"
#include "real/survey.hpp"

namespace real {

// Every column that a straight line passes, one step at a time, never across a corner.
template <typename Action>
void along_line(Metres from, Metres to, Action action) {
    int x = column(from.x), z = column(from.z);
    const int x1 = column(to.x), z1 = column(to.z), sx = x1 > x ? 1 : -1, sz = z1 > z ? 1 : -1;
    const std::int64_t nx = std::abs(x1 - x), nz = std::abs(z1 - z);
    std::int64_t ix = 0, iz = 0;
    action(x, z);
    while (ix < nx || iz < nz) {
        const bool step_x = (1 + 2 * ix) * nz < (1 + 2 * iz) * nx;
        (step_x ? x : z) += step_x ? sx : sz;
        ++(step_x ? ix : iz);
        action(x, z);
    }
}

// Collects the steps of many wires and places them together, when it is known what each one joins. Tripwire is the one block
// as thin as a wire. It has arms only in the wire's main direction: a slanted wire is then a row of straight pieces, each a
// block beside the last, where joined corners would draw a zigzag. The arms are worked out from the wires' own courses, which
// reach past the region's edge.
class Wires {
public:
    enum Axis : unsigned char { along_x = 1, along_z = 2 };
    static Axis axis_of(Metres from, Metres to) { return std::abs(to.x - from.x) >= std::abs(to.z - from.z) ? along_x : along_z; }
    void hang(int x, int y, int z, Axis axis) { steps_[{x, y, z}] |= axis; }
    // From one support to the next, hanging lower between them.
    void span(Metres from, double from_y, Metres to, double to_y, double sag);
    // Leaves out what would hang less than `clear` blocks above anything: there a wire is fixed to it.
    void draw(World& world, int clear);

private:
    std::map<std::array<int, 3>, unsigned char> steps_;  // which axes the wires through it have
};

}  // namespace real

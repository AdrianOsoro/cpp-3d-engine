// Wires overhead: over tracks, between the towers of power lines, and along streets.
#pragma once

#include <array>
#include <set>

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
// as thin as a wire, and it joins at corners, so that a slanted wire reads as one line. Its arms are worked out from the
// wires' own courses, which reach past the region's edge.
class Wires {
public:
    void hang(int x, int y, int z) { steps_.insert({x, y, z}); }
    // From one support to the next, hanging lower between them.
    void span(Metres from, double from_y, Metres to, double to_y, double sag);
    // Leaves out what would hang less than `clear` blocks above anything: there a wire is fixed to it.
    void draw(World& world, int clear);

private:
    std::set<std::array<int, 3>> steps_;
};

}  // namespace real

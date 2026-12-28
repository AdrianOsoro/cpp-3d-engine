// Finds the places in a building where no lamp reaches, and sets lamps there.
#pragma once

#include "core/world.hpp"

namespace shops {

struct Hall {
    int x0, z0, x1, z1;  // the edges, inclusive
    int ground, high;    // the lowest floor's blocks and the last height to look at
};

// Monsters appear only where there is no light at all from lamps. Where somebody could stand like that under a roof, a
// plain block of the ceiling, or else of the floor, becomes a lamp. Returns how many. The building must be complete.
int brighten(World& world, const Hall& hall);

}  // namespace shops

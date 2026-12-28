// Ships and boats built from blocks. On a vessel's draft y 0 is the highest layer of water, the bow is at x 0, the
// stern towards local east, and the middle line lies on z 0.
#pragma once

#include <cstdint>

#include "country/draft.hpp"

enum class Vessel : std::uint8_t { container_ship, bulk_carrier, ferry, tug, trawler };

struct VesselSize {
    int length;
    int half_beam;  // from the middle line to the outermost block
    int deck;       // height of the main deck's blocks; on the ferry that of the car deck
    int draught;    // blocks under water besides the top layer
};
// Cargo ships are built in two lengths.
VesselSize size_of(Vessel kind, bool longer = true);

void build_vessel(const Draft& draft, Vessel kind, std::uint64_t seed, bool longer = true);

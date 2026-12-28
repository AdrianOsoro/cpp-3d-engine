// Aircraft built from blocks. Each is drawn on a draft whose ground is y 0, with its nose at x 0, its tail towards
// local east and its middle line on z 0. Doors are on the side of local south.
#pragma once

#include <cstdint>
#include <string_view>

#include "country/draft.hpp"

enum class Aircraft : std::uint8_t { wide_airliner, airliner, regional_jet, freighter, propeller_high, propeller_low, glider, helicopter };

struct AircraftSize {
    int length;     // from nose to tail
    int half_span;  // from the middle line to a wing tip
    int door_x;     // the middle of the front door, or -1 if there is no cabin to walk into
    int door_z;     // the hull's outer block beside it
    int floor;      // height of the block one stands on inside
};
AircraftSize size_of(Aircraft kind);

// An invented airline's colours. Names are block colours: "white", "light_blue".
struct AirlineLivery {
    std::string_view body, belly, stripe, tail, accent, seats;
};
AirlineLivery airline_livery(std::uint64_t seed);

void build_aircraft(const Draft& draft, Aircraft kind, const AirlineLivery& colours);

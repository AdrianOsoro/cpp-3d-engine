// The vehicles of public services, and the things their crews carry about: cones, ladders, stretchers, smoke.
#pragma once

#include <array>
#include <string_view>

#include "life/vehicles.hpp"

namespace services {

// Numbers of models.
struct ServiceProps {
    std::uint16_t blue_light, amber_light;  // a lamp that moves from side to side on a roof
    std::uint16_t cone, barrier, works_sign, triangle, stop_board;
    std::uint16_t ladder, long_ladder, hose, jet, stretcher, patient;
    std::array<std::uint16_t, 3> smoke;
    std::uint16_t burning_bin, bin, sacks, parcel, barrow, roller, heap, gondola, broom_cart, letters;
    std::uint16_t dark_signals[2][2];       // by [north-south is the boulevard][east-west is the boulevard]
};

// Numbers of kinds in the fleet.
struct ServiceKinds {
    int police, ambulance, fire_engine, rubbish_truck, sweeper, post_van, works_truck, tow_truck, plough, guard;
};

struct ServiceFleet {
    ServiceProps props;
    ServiceKinds kinds;
};

// Adds what is missing. A kind that the fleet already has under one of the usual names is used as it is, if it is
// short enough to turn in a street.
ServiceFleet add_services(Fleet& fleet);
int kind_named(const Fleet& fleet, std::string_view name);  // -1 if there is none

}  // namespace services

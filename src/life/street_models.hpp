// What people at work in the street put up: vans, stalls, tables and chairs, a musician's things, a dog's lead.
#pragma once

#include <array>
#include <string_view>
#include <vector>

#include "life/orders.hpp"

// A van or stall. Its long side lies along x, and it sells towards +z. The seller stands at `seller_z`, so high above the ground.
struct Vendor {
    std::string_view model;
    double length, depth, seller_y, seller_z;
    double opens, closes;    // hours; past midnight counts on from 24
    std::string_view sells;  // the item its customers carry off
};
inline constexpr std::array<Vendor, 6> kVendors{{
    {"coffee van", 4.4, 2.1, 0.45, 0.2, 6.5, 16, "flower_pot"},
    {"fruit stall", 2.8, 1.9, 0, -0.55, 8, 18, "apple"},
    {"dumpling van", 4.4, 2.1, 0.45, 0.2, 11, 25, "baked_potato"},
    {"flower stall", 2.8, 1.9, 0, -0.55, 8, 19, "poppy"},
    {"sausage stall", 2.8, 1.9, 0, -0.55, 10, 24, "bread"},
    {"ice cream van", 4.4, 2.1, 0.45, 0.2, 11, 21, "snowball"},
}};

// So far a dog walks ahead of its owner: the model "lead" reaches from a hand to its collar.
inline constexpr double kDogAhead = 1.35;
inline constexpr double kChairSeat = 0.46;  // the chair's model has its own place there, for whoever sits on it

std::vector<Model> street_models();

// Vehicles at work, for the fleet: they drive as others do, and stop at the kerb now and then (street_kerb.hpp).
Model rubbish_truck();
Model parcel_van();
Model street_sweeper();

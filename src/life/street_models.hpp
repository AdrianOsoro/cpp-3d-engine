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

// Where a dog walks, seen from the hand that holds its lead: the model "lead" reaches from one to the other.
inline constexpr double kDogLeft = -0.35, kDogAhead = 1.35;
inline constexpr double kChairSeat = 0.46;  // the chair's model has its own place there, for whoever sits on it

std::vector<Model> street_models();

// How a seaport is laid out. In its own coordinates x runs along the shore and z from the land out to the open sea.
#pragma once

#include "country/airport_plan.hpp"

namespace airsea {

struct HarbourPlan {
    Lie lie;          // length runs along the shore, depth out to sea
    int quay;         // z of the quay's outermost blocks; beyond it is water
    bool longer;      // room for a cargo ship of the longer kind
    int ship_x;       // where its bow lies
    int free_ferry_x; // the middle of the ferry berth that is kept empty
    int ferry_x;      // the middle of the one where a ferry lies, or -1
    int boats_x;      // the middle of the fishing boats' corner
    bool jetty_wide;  // room for boats on both sides of the jetty
    int customs_x, customs_z;
    Dir gate;         // the local side where the drive arrives: west, east or north
    int gate_at;      // and where on that side
};
HarbourPlan plan_harbour(const Atlas& atlas, const Site& site);

inline constexpr int kWater = -2;   // height of the water's top layer, counted from the quay
inline constexpr int kCraneBeam = 27;    // height of the cranes' booms above the quay
inline constexpr int kFirstCrane = 22;   // from the ship's bow to the first crane
inline constexpr int kLighthouseTop = 24;
inline constexpr int kMoleWidth = 9;
inline constexpr int kBank = 8;     // how wide the slope is between the harbour and higher land around it

}  // namespace airsea

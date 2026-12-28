// The measures of the built world that the simulation relies on, all in one place. They repeat constants of
// src/metro/metro.cpp and src/country/roads.cpp; if those change, only this file has to follow.
#pragma once

#include <array>
#include <cstdint>

#include "country/atlas.hpp"

namespace streets {

inline constexpr int spacing = 64;
inline constexpr int first = 64, last = 448;
inline constexpr int middle = 256;  // the boulevard, both ways
inline constexpr int count = (last - first) / spacing + 1;
constexpr int line(int index) { return first + index * spacing; }
constexpr bool is_boulevard(int at) { return at == middle; }
// Melbourne has a plan of its own; until its streets carry traffic, nothing may take it for one of these grids.
inline bool has_grid(const CitySite& site) { return site.character != Character::melbourne; }
constexpr bool leaves_city(int at) { return at == middle || at == middle - 2 * spacing || at == middle + 2 * spacing; }

// In blocks to either side of the middle block, so a road covers 2 * half + 1. Its true middle is half a block further.
constexpr double half_road(bool boulevard) { return boulevard ? 12 : 3; }
inline constexpr double centre = 0.5;
// From the crossing's edge to where vehicles wait: past the zebra crossing, before the stop line.
inline constexpr double stop_before = 4.2;
inline constexpr double zebra_from = 0.0, zebra_to = 3.0;
constexpr double edge(bool boulevard) { return half_road(boulevard) + 0.5; }

inline constexpr std::array<double, 1> street_lanes{2.0};
inline constexpr std::array<double, 2> boulevard_lanes{4.0, 8.0};

// People walk clear of lamps, trees and signal posts: further out near a boulevard's corners.
constexpr double pavement(bool boulevard) { return boulevard ? 13.0 : 6.0; }
constexpr double pavement_corner(bool boulevard) { return boulevard ? 14.0 : 6.0; }
inline constexpr double corner_reach = 17;

// Rows of parking bays, if a block between streets is a car park: from the block's own corner.
inline constexpr int bay_first_x = 3, bay_every_x = 4, bay_first_z = 3, bay_every_z = 14, bay_length = 5;
constexpr int block_starts(int at) { return at + (is_boulevard(at) ? 15 : 6) + 1; }
constexpr int block_ends(int at) { return at + spacing - (is_boulevard(at + spacing) ? 15 : 6) - 1; }

}  // namespace streets

namespace country {

inline constexpr std::array<double, 2> freeway_lanes{4.0, 8.0};
inline constexpr std::array<double, 1> paved_lanes{2.2};
inline constexpr std::array<double, 1> dirt_lanes{1.25};
// Walkers keep to the left verge, facing the traffic; reflector posts stand on the other one.
inline constexpr double paved_verge = -3.72;

}  // namespace country

namespace old_town {

inline constexpr double cart_lane = 1.0;
// Carts and passers-by stay out of the market, where a monument and stalls stand; those who shop there find their own way.
inline constexpr double market_x = 240, market_z = 322, market_radius = 25;
constexpr bool in_market(double x, double z) { return (x - market_x) * (x - market_x) + (z - market_z) * (z - market_z) < market_radius * market_radius; }
inline constexpr int quay_z0 = 429, quay_z1 = 439, quay_x0 = 80, quay_x1 = 430;
inline constexpr int no_ships_below_z = 640, no_ships_x0 = -60, no_ships_x1 = 580;  // the harbour has ships of its own

}  // namespace old_town

// Signals: north-south green, amber, all red, east-west green, amber, all red.
inline constexpr int kSignalPhases = 6;
inline constexpr std::array<double, kSignalPhases> kPhaseSeconds{11, 2.5, 2, 11, 2.5, 2};

enum class Lamp : std::uint8_t { green, amber, red };
constexpr Lamp lamp_for(int phase, bool north_south) {
    const int own = north_south ? phase : (phase + kSignalPhases / 2) % kSignalPhases;
    return own == 0 ? Lamp::green : own == 1 ? Lamp::amber : Lamp::red;
}

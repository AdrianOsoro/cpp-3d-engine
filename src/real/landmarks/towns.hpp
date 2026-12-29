// The well-known places outside the city, a file for each town. landmarks.cpp and buildings.cpp call these at the same steps
// as for the city's own landmarks.
#pragma once

#include "real/landmarks/pieces.hpp"
#include "real/site.hpp"

namespace real::built {

void dress_town_landmark(Job& job);
bool build_town_landmark(Job& job);  // true if nothing more is to be built of this part
void crown_town_landmark(Job& job);

// Piers that the map draws as an outline over the water: a deck on piles, laid before the houses that stand on it.
void lay_piers(World& world, const Tile& tile, const Field& field);
bool on_deck(const Tile& tile, double x, double z);

// geelong.cpp
bool build_geelong_carousel(Job& job);
void dress_geelong(Job& job);
// airport.cpp
bool build_airport(Job& job);
void dress_airport(Job& job);
void crown_airport(Job& job);
// goldfields.cpp
void dress_goldfields(Job& job);
void crown_goldfields(Job& job);
double stately_height(const Building& building);  // to the top of its tower or spire; 0: not one of them
bool in_gold_town(double x, double z);  // Sovereign Hill, where nothing is paved
// werribee.cpp
void dress_werribee(Job& job);
void crown_werribee(Job& job);

}  // namespace real::built

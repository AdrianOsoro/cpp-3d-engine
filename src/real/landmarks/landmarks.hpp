// One function for each step of each landmark; landmarks.cpp calls them by the names of the map.
#pragma once

#include <vector>

#include "real/site.hpp"
#include "real/station_ways.hpp"

namespace real::built {

bool is_flinders(const Building& building);
bool in_flinders_hall(int x, int z);  // concourse.cpp
bool in_flinders_hall_or_walk(int x, int z);
void build_flinders_hall(const Job& job);
// Behind its gates a walk joins the platforms. How far a column lies beyond it, on the way to the platforms; and the place that
// lies so far beyond it, `v` from the middle of the dome towards the river.
double behind_walk(int x, int z);
Metres beyond_walk(double u, double v);
inline constexpr double kWalkFrom = -13, kWalkTo = 103;
struct GatePlace {
    Metres at, to;
    double width;
};
std::vector<GatePlace> gate_places();
// platforms.cpp: the floor of the station's platforms, once everything on them stands.
void lay_platforms(World& world, const PlatformFloors& floors);
void dress_flinders(Job& job);
bool build_flinders_dome(Job& job);
void crown_flinders(Job& job);

bool build_stadium(Job& job);
void crown_arena(Job& job);
bool build_southern_cross(Job& job);
bool build_market_sheds(Job& job);

bool build_carousel(Job& job);
void crown_ghost_train(Job& job);
void crown_corner_pub(Job& job);
void crown_palais(Job& job);
void crown_southbank(Job& job);
}  // namespace real::built

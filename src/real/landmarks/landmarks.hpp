// One function for each step of each landmark; landmarks.cpp calls them by the names of the map.
#pragma once

#include "real/site.hpp"

namespace real::built {

bool is_flinders(const Building& building);
bool in_flinders_hall(int x, int z);  // concourse.cpp
void build_flinders_hall(const Job& job);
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

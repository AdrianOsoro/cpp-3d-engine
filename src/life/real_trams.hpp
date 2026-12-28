// The tram tracks of one region of the real map as lanes of their own, joined where tracks part, meet and cross each other.
// What trams and other traffic do where they share the road is decided later; see tracks.hpp.
#pragma once

#include "life/real_roads.hpp"

// Adds lanes with Way::tram and the junctions between them. Like the roads they are cut where the next region begins.
void add_tracks(RoadPlan& plan, const real::Tile& tile, const World* built);

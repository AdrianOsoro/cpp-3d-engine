#pragma once

#include "melbourne/town.hpp"

namespace melbourne {

void build_sport(const Town& t);    // the MCG and the tennis arena
void build_library(const Town& t);  // the State Library with its lawn and domed reading room
void build_exhibition(const Town& t);  // the Royal Exhibition Building
void build_parliament(const Town& t);
void build_shrine(const Town& t);
void build_market(const Town& t);
void build_stadium(const Town& t);     // in Docklands
// A row of terraces along the front of a plot 13 deep; with a shop at its right end if wanted.
void build_terraces(const Town& t, const Block& b, Dir front, bool shops);
void build_south(const Town& t);    // Eureka Tower, the concert hall and the theatres

}  // namespace melbourne

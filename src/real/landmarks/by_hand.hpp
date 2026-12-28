// Well-known places outside the buildings: built last, from the finished ground. Apart from towns.hpp, since the ground's Field
// and the buildings' have one name.
#pragma once

#include "real/ground.hpp"

namespace real {

void build_echuca(World& world, const Ground& ground);   // echuca.cpp: the red gum wharf and the paddle steamers
void build_fountain(World& world, const Ground& ground); // fountain.cpp: Alexandra Fountain in Bendigo

}  // namespace real

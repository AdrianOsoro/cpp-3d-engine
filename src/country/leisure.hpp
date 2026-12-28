// Places people go in their free time, and old ones they come to look at. Each builder fills one site completely:
// drive, paths, buildings, grass and trees.
#pragma once

#include <string_view>
#include <vector>

#include "country/sites.hpp"

void build_theme_park(World& world, const Atlas& atlas, const Site& site);
void build_zoo(World& world, const Atlas& atlas, const Site& site);
void build_golf_course(World& world, const Atlas& atlas, const Site& site);
void build_ski_resort(World& world, const Atlas& atlas, const Site& site);
void build_race_track(World& world, const Atlas& atlas, const Site& site);
void build_festival(World& world, const Atlas& atlas, const Site& site);
void build_castle_ruin(World& world, const Atlas& atlas, const Site& site);
void build_monastery(World& world, const Atlas& atlas, const Site& site);
void build_camp_site(World& world, const Atlas& atlas, const Site& site);

// Where animals live in a zoo. The land inside the box is fenced, and safe to put these animals on.
struct Enclosure {
    std::string_view animal;  // a Minecraft entity, such as "camel"
    int count;
    int x0, z0, x1, z1;       // in the world, both corners included, inside the barrier
    int feet_y;               // where an animal stands, or swims
    bool in_water;
};
std::vector<Enclosure> zoo_enclosures(const Site& zoo);

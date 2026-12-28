// Things that airports, airfields and seaports share: the drive to the road, cars, lamps, fences and containers.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "country/atlas.hpp"
#include "country/draft.hpp"
#include "country/sites.hpp"

namespace airsea {

Bounds bounds_of(const Site& site);

// Builds a drive over the land from a site's edge to the road it belongs to, round houses and other sites. It starts
// just outside (x, z), which lies on the edge, and leaves towards `out`. False if there is no way through.
bool lay_drive(World& world, const Atlas& atlas, const Site& site, int x, int z, Dir out, double half_width);

// Everything below stands on y 0 of its draft and has its nearest left corner at 0, 0.
void car(const Draft& at, std::uint64_t seed);                               // 5 long towards local east, 3 wide
void van(const Draft& at, std::string_view colour, bool flashing = false);  // 6 long, 3 wide
void lorry(const Draft& at, std::string_view cab, std::string_view box);     // 13 long, 3 wide
// For a vehicle of this length that waits with its left side at a kerb on local south: traffic keeps left in the world, so in
// a mirrored draft it has to face the other way.
Draft beside_kerb(const Draft& at, int length);
void bus(const Draft& at, std::string_view colour);                          // 11 long, 3 wide; can be boarded
void street_lamp(const Draft& at, Dir arm);
void floodlight(const Draft& at, int height);
void bench(const Draft& at);  // 3 long, looking to local south
void hedge(const Draft& draft, int x0, int z0, int x1, int z1);
void tree(const Draft& draft, int x, int z, Climate climate, std::uint64_t seed);
// A fence of wire between posts, `height` high, along a straight line that includes both ends.
void wire_fence(const Draft& draft, int x0, int z0, int x1, int z1, int height);
// A shipping container, 3 wide and 3 high; `length` blocks along local east.
void container(const Draft& at, int length, std::uint64_t seed, bool open_end = false);
// Stairs that wind up inside a tower, half a block at a time, from y 0 to a floor at `top` that they also lay. The draft's
// origin is the tower's middle; they fill 5 by 5 blocks and begin beside (-2, -3), where the door belongs.
void winding_stairs(const Draft& at, int top, std::string_view core, std::string_view floor, std::string_view step);
// The colour of the grass, sand or snow around.
Mix turf(World& world, Climate climate);

}  // namespace airsea

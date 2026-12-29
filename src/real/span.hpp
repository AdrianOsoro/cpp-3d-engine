// How deep and how high the blocks of one real region reach. Victoria rises from the sea to almost 2,000 m, so each region
// holds only the heights it needs: empty sky and deep rock would cost memory and time in every region.
#pragma once

#include "real/tile.hpp"

namespace real {

struct Span {
    int bottom, top;  // both multiples of 16; the highest block lies at top - 1
};

// What the world on the server must be able to hold (scripts/setup-server.sh makes it so).
inline constexpr int kWorldBottom = -64;
inline constexpr int kWorldTop = 2032;

// From well under the lowest land, for tunnels and cuttings, to above the highest roof or tree. It depends on the tile alone.
// Throws if the world cannot hold it.
Span span_of(const Tile& tile);
// How high a landmark made by hand rises where the map does not know it, metres above its ground; 0: the map's height is enough.
double height_by_hand(const Building& building);  // landmarks/towns.cpp

}  // namespace real

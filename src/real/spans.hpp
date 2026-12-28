// The overhead wires of the trams, as straight lines between exact points. Most streets lie slanted to the blocks, and no row
// of blocks makes a clean wire there; so the life program draws these as thin displays, and no tram has wires of blocks.
#pragma once

#include <cstdint>
#include <vector>

#include "real/ground.hpp"

namespace real {

enum class SpanKind : std::uint8_t {
    contact,  // over the track
    holder    // from a pole to the contact wire of its track
};
struct WireSpan {
    double x0, y0, z0, x1, y1, z1;  // in the world's coordinates, the middle of the wire at both ends
    SpanKind kind;
};
// From the tile alone, always in the same order. A span belongs to the region that holds its middle; its ends may lie outside.
std::vector<WireSpan> tram_wires(const Survey& survey, const Ground& ground);

// A pole beside a tram track. The map knows the tracks but not their poles, so where these stand is invented.
struct TramPole {
    int x, foot, z, top;            // its lowest and highest block
    double wire_x, wire_y, wire_z;  // the point of the contact wire that it holds
    bool on_ground;                 // not on a bridge
};
std::vector<TramPole> tram_poles(const Survey& survey, const Ground& ground);

}  // namespace real

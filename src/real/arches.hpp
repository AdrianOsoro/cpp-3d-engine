// The true shapes of bridges over the Yarra that people know by sight. All other bridges are plain decks on piers.
#pragma once

#include <string_view>
#include <vector>

#include "core/world.hpp"
#include "real/survey.hpp"

namespace real {

struct BridgeStyle {
    std::string_view street;  // the map's name for the way over it
    int spans;
    enum Form { iron_arches, concrete_arches, girders } form;
    float pier;               // width, along the bridge
    bool half_columns, lamps; // at the piers' ends
    std::string_view parapet, pedestal;
};

// A bridge with all the ways on it, as one body: along it runs t from one bank to the other, across it runs `side`.
struct RiverBridge {
    const BridgeStyle* style = nullptr;
    Metres from, ahead;       // ahead is a unit vector
    float length = 0;         // over the water
    float low = 0, high = 0;  // its edges, as `side`
    int water = 0;            // the block of the water's surface

    float t_at(int x, int z) const { return static_cast<float>((x + 0.5 - from.x) * ahead.x + (z + 0.5 - from.z) * ahead.z); }
    float side_at(int x, int z) const { return static_cast<float>((z + 0.5 - from.z) * ahead.x - (x + 0.5 - from.x) * ahead.z); }
    float to_pier(float t) const;  // from the middle of the nearest pier
};

std::vector<RiverBridge> river_bridges(const Survey& survey);
const RiverBridge* bridge_at(const std::vector<RiverBridge>& bridges, int x, int z, float beyond);
// Everything below a column of the deck. `under` is the highest block that is still free; `face` marks the outermost columns.
void build_under(World& world, const RiverBridge& bridge, int x, int z, int under, bool face);
// The ends of the piers, which stand out beyond the deck, with what they carry. `deck` is the height of the deck's surface.
void build_pier_heads(World& world, const RiverBridge& bridge, int deck);

}  // namespace real

// Puts the atlas's rivers and lakes into one region.
#pragma once

#include "core/world.hpp"
#include "city/plan.hpp"
#include "country/atlas.hpp"
#include "country/roads.hpp"
#include "country/surface.hpp"

namespace nature {

struct Waters {
    Map<float> out;      // beyond the edge of the nearest river or lake; negative in it, large where none is near
    Map<float> bed;      // the planned height of the land
    Map<short> level;    // of that nearest water's surface
    Map<unsigned char> wet;    // whether water covers this column; the sea does not count
    Map<unsigned char> still;  // whether it is a lake
    // Within the region or one column beyond it: the height of the river or lake there, 0 if it is dry.
    int level_at(const Atlas& atlas, const World& world, int x, int z) const;
};

// `height` is the land as the atlas has it, before anything else shaped it.
Waters lay_out_waters(const Atlas& atlas, int region_x, int region_z, const Map<float>& height);
// Roads and building sites move the land about; this puts the beds back, and the banks that hold the water.
void hold_waters(Map<float>& height, Waters& waters, const RoadLayers& roads, const Atlas& atlas, const World& world);
// Beds, banks, the water itself and its falls. Run once the ground is in place.
void fill_waters(World& world, const Atlas& atlas, const Map<float>& height, const Waters& waters, const Weather& weather);
// Walls up water that a tunnel or a cutting has laid open. Run once nothing more is dug.
void dam_waters(World& world, const Map<float>& height, const Waters& waters);
// Reeds, lilies, stones and what else grows and lies there. `used` marks where nothing may be put.
void dress_waters(World& world, const Atlas& atlas, const Map<float>& height, const Waters& waters, const Weather& weather, const Map<unsigned char>& used);

}  // namespace nature

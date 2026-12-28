// Draws the atlas's roads into a region: which columns they cover, and then their surfaces, bridges and tunnels.
#pragma once

#include <string_view>

#include "city/plan.hpp"
#include "core/world.hpp"
#include "country/atlas.hpp"
#include "country/resort.hpp"

// Australia paints the lines between opposite directions white, countries that keep right mostly yellow.
inline constexpr std::string_view kMiddleLine = kDriveOnLeft ? "white_concrete" : "yellow_concrete";

struct RoadCell {
    const Highway* road = nullptr;
    const RoadPoint* point = nullptr;  // the nearest point of the road's middle line
    RoadKind kind = RoadKind::path;
    float side = 0;                    // signed distance from that line, positive on the right
    float out = 1e6f;                  // distance beyond the road's edge; negative on it
};

struct RoadLayers {
    // Freeways may pass over smaller roads and rails may cross them, so they are kept apart. Cells use coordinates
    // within the region.
    Map<RoadCell> freeway;
    Map<RoadCell> rail;
    Map<RoadCell> minor;
    std::vector<std::shared_ptr<const Highway>> roads;
};

// The atlas's roads and the lanes of the resorts.
RoadLayers lay_out_roads(const Atlas& atlas, int region_x, int region_z, const Coast& coast);
// Raises or lowers the land so roads on the ground meet it at a slope.
void shape_land(Map<float>& height, const RoadLayers& layers);
// Run after the ground is in place.
void build_roads(World& world, const Atlas& atlas, const Map<float>& height, const RoadLayers& layers);
// Whether the road on this column runs into the freeway here: a ramp's first or last stretch.
bool merges(const RoadCell& freeway, const RoadCell& other);

// Shared by everything that is built in the countryside besides roads: planners first level the ground and claim it,
// and leave behind the work to be done once the ground and the roads are in place.
#pragma once

#include <functional>
#include <vector>

#include "country/props.hpp"
#include "country/roads.hpp"

struct Groundwork {
    World& world;
    const Atlas& atlas;
    Map<float>& height;
    Map<unsigned char>& used;
    const RoadLayers& roads;
    std::vector<std::function<void()>> later{};

    int region_x() const { return world.x0() / region_size; }
    int region_z() const { return world.z0() / region_size; }
    // World coordinates; outside the region there is no answer, so ask only inside.
    bool inside(int x, int z) const { return Map<int>::inside(x - world.x0(), z - world.z0()); }
    int ground(int x, int z) const { return inside(x, z) ? static_cast<int>(height(x - world.x0(), z - world.z0())) : bottom_y; }
    bool on_road(int x, int z, float margin = 0) const;
    bool is_used(int x, int z) const { return inside(x, z) && used(x - world.x0(), z - world.z0()) != 0; }

    // Is this part of the plot dry, unclaimed, clear of roads and within `slope` of the plot's own height?
    bool is_free(const Plot& plot, int u0, int v0, int u1, int v1, int slope, float from_roads = 1) const;
    // Makes it level with the plot and slopes the land around it to match. Roads keep their own ground.
    void level(const Plot& plot, int u0, int v0, int u1, int v1, double bank_slope = 0.62);
    // Paints the plot's surface wherever no road runs.
    void pave(const Plot& plot, int u0, int v0, int u1, int v1, const Mix& mix) const;
};

void plan_service_area(Groundwork& works);
void plan_stations(Groundwork& works);
void plan_capital_gate(Groundwork& works);
// In the capital's own region: leads its main road on to the edge, where the road from the gateway arrives.
void finish_capital_roads(World& world, const Atlas& atlas);
void plan_village(Groundwork& works);
void plan_sights(Groundwork& works);
// A small fuel station beside a paved road near the village; not every village has one.
void plan_village_fuel(Groundwork& works);

#pragma once

#include <optional>

#include "core/world.hpp"
#include "country/atlas.hpp"

struct Arrival {
    Vec3 feet;
    int yaw;  // in Minecraft's degrees: 0 looks south, 90 west
};

// A good place out of doors to see a finished region from: the market, a city's central pavement, or by the village.
// Empty if the region is all water.
std::optional<Arrival> arrival_in(const World& world, const Atlas& atlas);

// Puts a board in sight of that place that says where one is and what lies around. Everything else must stand already.
void welcome_visitors(World& world, const Atlas& atlas);

// Puts names on finished parts of the world: streets, houses, shops, villages, roads and gates. Each function looks for
// free places by itself, so it works on whatever the generators built. Call them after everything else is built and before
// settle_plants and connect_blocks.
#pragma once

#include <cstdint>
#include <span>
#include <string_view>

#include "building/style.hpp"
#include "city/plan.hpp"
#include "core/world.hpp"
#include "country/atlas.hpp"
#include "words/names.hpp"

// A sign over the door of a shop, workshop or inn, and a name plate on some homes. (x, y, z) is the free cell in front of
// the door at the height of its lower half, and `street` the side the house faces.
void label_house(World& world, Trade trade, int x, int y, int z, Dir street, std::uint64_t place);
// The same for a shop in a modern building: a hanging sign and a plate by the door. If `letters_y` is not 0, also a word in
// big letters centred over the door, starting at that height, where the front has room for it.
void label_shop(World& world, int x, int y, int z, Dir street, std::uint64_t place, names::Shop kind, int letters_y = 0);
// What a market stall sells. (x, y, z) is the free cell in front of its counter.
void label_stall(World& world, int x, int y, int z, Dir street, std::uint64_t place);

void label_city(World& world, const Atlas& atlas);     // street corners, the city's gates, books
void label_country(World& world, const Atlas& atlas);  // villages, junctions, distances, freeways, books
void label_capital(World& world, const CityPlan& plan, std::uint64_t world_seed);  // districts, streets, gates, market, books

// Melbourne has its own plan of streets, so whoever builds it passes on where names belong. All x and z are in the world;
// `street_y` is the block people walk on.
struct StreetCorner {
    int x, z;            // where the middle lines cross
    int half_x, half_z;  // from there to the outer edges of the footpaths, along x and along z
    std::string_view north_south, east_west;
};
struct TramStopSign {
    int x, z;  // near the poles of the stop: white below lime, as Melbourne's stops have
    std::string_view name, route;
};
void label_melbourne(World& world, int street_y, std::span<const StreetCorner> corners, std::span<const TramStopSign> stops);

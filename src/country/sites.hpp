// Big places in the countryside: airports, factories, theme parks and so on. This decides where they lie, so that they
// keep clear of roads, villages and each other; the builders of each kind fill in what stands there.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "core/world.hpp"
#include "country/atlas.hpp"

enum class SiteKind : std::uint8_t {
    airport, seaport, airfield, rail_yard,
    power_station, wind_farm, solar_farm, quarry, factory, warehouses, sawmill, oil_works,
    theme_park, zoo, golf_course, ski_resort, race_track, festival, castle_ruin, monastery, camp_site,
    // Wonders: rare, see wonders.hpp.
    space_centre, observatory, mountain_temple, palace, great_statue,
    // Special places of ordinary size.
    christmas_town, stone_circle, botanical_garden, university, oasis_town, tree_village,
};

struct Site {
    SiteKind kind;
    int x0, z0, x1, z1;  // in the world, both corners included
    int ground;          // everything within is level at this height, except by the sea
    bool by_sea;         // part of it is water; ground is then the height of a quay, and the land is not levelled
    Dir front;           // the side nearest to a road
    double road_x, road_z, road_height;  // where a drive can join that road
    std::uint64_t seed;
    int width() const { return x1 - x0 + 1; }
    int depth() const { return z1 - z0 + 1; }
};

// The kinds that have a builder. A kind that is not listed is never given any land.
std::span<const SiteKind> offered_sites();

// The sites of one countryside region, largest first; none in a city's region. Always the same for the same atlas.
std::vector<Site> sites_in(const Atlas& atlas, int region_x, int region_z, std::span<const SiteKind> offered = offered_sites());

// The most level dry place of this size in a region, clear of its roads and village, if it has one; its kind is not set.
std::optional<Site> roomiest(const Atlas& atlas, int region_x, int region_z, int length, int width, int unevenness);

// Builds one site. The land is level and bare: grass, sand or snow by climate, with nothing on it.
void build_site(World& world, const Atlas& atlas, const Site& site);

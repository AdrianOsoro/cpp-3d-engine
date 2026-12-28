// Seaside resorts and lighthouses: where they are and what lies where in them. They depend only on the atlas and the
// region, and each one lies wholly inside its region, so other programs (the one that adds people, say) can ask for
// the same places without building anything.
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "core/world.hpp"
#include "country/atlas.hpp"

enum class ResortKind : std::uint8_t { village_beach, city_beach, winter_harbour };

enum class ZoneKind : std::uint8_t {
    sand,         // loungers, towels and games; the water's edge crosses it, so ask for the ground's height
    swimming,     // shallow water inside the line of buoys; y is the water's surface
    promenade,
    pier,         // the walkway only
    funfair,      // the wide end of the pier
    marina,       // the quay
    car_park,     // bays stand on both sides of a lane that runs inland
    hotel, cafe, kiosk, huts, volleyball, garden
};

// World coordinates, both ends included. People stand on top of the block at `y`.
struct Zone {
    ZoneKind kind;
    int x0, z0, x1, z1;
    int y;
};

inline constexpr int kPromenadeY = 67;
inline constexpr int kQuayY = 65;
inline constexpr int kPromenadeWidth = 7;

struct Resort {
    int region_x, region_z;
    ResortKind kind;
    Dir sea;          // the way the sea lies
    int x, z;         // where u = 0, v = 0 is in the world
    int length;       // u runs from 0 to length - 1 along the beach, v runs inland
    std::vector<int> shore;  // for each u, the v of the first dry block
    int promenade;    // the v of its edge above the beach
    int back;         // the v of the last levelled row behind the buildings
    int sea_end;      // the lowest v that anything reaches
    int beach_from, beach_to;  // the u of the sand's ends
    int marina_from = 0, marina_to = -1, quay = 0;  // u range, and the v of the quay's edge; empty without a marina
    int car_park_from, car_park_to;
    int pier_at = -1;  // the u of its middle; -1 for none
    bool funfair = false;
    std::uint64_t seed;
    std::vector<Zone> zones;
    std::shared_ptr<const Highway> lane;  // from the car park to the nearest road

    int wx(int u, int v) const { return x + dx(turn(sea, 3)) * u - dx(sea) * v; }
    int wz(int u, int v) const { return z + dz(turn(sea, 3)) * u - dz(sea) * v; }
};

struct Lighthouse {
    int x, y, z;  // y is the ground it stands on
    Dir land;     // the way its door faces
};

struct Coast {
    std::vector<Resort> resorts;
    std::optional<Lighthouse> lighthouse;
};

// Takes some 20 ms, so keep the answer rather than asking again.
Coast find_coast(const Atlas& atlas, int region_x, int region_z);
// A track or footpath that runs through the resort is left out when the region is built.
bool in_the_way(const Resort& resort, const Highway& road);

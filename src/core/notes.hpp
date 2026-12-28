// What the builders of a region say about what they built. The automatic checks (src/validate) rely on it instead of
// guessing from blocks. Nothing here changes what is built.
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// A building whose rooms people should be able to reach, find lit, and see from outside without large bare walls.
struct BuildingNote {
    int x0, z0, x1, z1;  // both ends included
    int y;               // height of the ground floor
    std::string what;
};

// The first six are in the order of RoadKind.
enum class RoadUse : std::uint8_t { freeway, paved, dirt, path, ramp, rail, street };

// One column of a road that is meant to be driven or walked on, without its verges, kerbs and railings.
struct RoadNote {
    int x, y, z;  // the top full block of the surface; a bottom slab may lie on it
    RoadUse use;
};

// A place somebody should be able to walk to: a ward, a platform, a viewpoint.
struct PlaceNote {
    int x, y, z;  // feet
    std::string what;
};

struct Notes {
    std::vector<BuildingNote> buildings;
    std::vector<RoadNote> roads;
    std::vector<PlaceNote> places;

    void building(int x0, int z0, int x1, int z1, int y, std::string what) { buildings.push_back({x0, z0, x1, z1, y, std::move(what)}); }
    void road(int x, int y, int z, RoadUse use) { roads.push_back({x, y, z, use}); }
    void place(int x, int y, int z, std::string what) { places.push_back({x, y, z, std::move(what)}); }
};

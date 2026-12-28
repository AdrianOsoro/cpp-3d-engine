// Shared by the files that bring people into a region: what kind of place it is, and which ground is free to use.
#pragma once

#include <vector>

#include "city/plan.hpp"
#include "core/noise.hpp"
#include "country/atlas.hpp"
#include "detail/survey.hpp"

namespace jobs {

enum class PlaceKind : std::uint8_t { city, old_town, country };

struct Town {
    World& world;
    PlaceKind kind;
    Climate climate;
    std::uint64_t seed;
    // For each column, counted from the region's corner:
    Map<std::int16_t> level;       // about where feet are at street level, in half blocks above bottom_y
    Map<unsigned char> lane;       // people walk by here, so nothing stands here
    Map<unsigned char> road;       // vehicles drive here
    Map<unsigned char> taken;      // something of ours stands here or needs the room
    Map<unsigned char> modern;     // food trucks and police rather than barrows and guards
    Map<unsigned char> beach;      // where people lie in the sun
    Map<float> busy;               // 0 nobody, 1 the busiest corner of a city
    std::vector<Vec3> starts;      // where one surely can walk; y in half blocks

    explicit Town(World& w, PlaceKind k, Climate c, std::uint64_t s) : world(w), kind(k), climate(c), seed(s) {}
    int x(int column) const { return world.x0() + column; }
    int z(int row) const { return world.z0() + row; }
};

// vendors.cpp: puts up stalls, carts, trucks, terraces, shelters and benches, with their posts.
void set_up_stalls(Town& town, const Survey& survey);
// posts.cpp: everyone whose place shows in the furniture, then people out of doors.
void find_work(Town& town, const Survey& survey);
void fill_open_ground(Town& town, const Survey& survey);
// Drops posts where nobody could be, sets feet on the floor, and draws the map of the street.
void settle_posts(Town& town, const Survey& survey);

}  // namespace jobs

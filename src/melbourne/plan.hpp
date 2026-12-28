// The plan of Melbourne as plain numbers: streets, crossings, the river, blocks and tram lines. It keeps the true order of
// places at about a third of their size. The builders, the traffic and the trams all read it from here.
//
// Coordinates count from the north-west corner of its region; `street_level` is the height of every street.
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "aussie/area.hpp"
#include "core/world.hpp"

namespace melbourne {

inline constexpr int kX0 = aussie::kMelbourneX * region_size, kZ0 = aussie::kMelbourneZ * region_size;
inline constexpr int street_level = 68;
constexpr bool is_here(int region_x, int region_z) { return region_x == aussie::kMelbourneX && region_z == aussie::kMelbourneZ; }

enum class StreetKind : std::uint8_t {
    tram,       // tracks in the middle, a lane for cars on either side
    mall,       // tracks, bicycles and people only
    car,        // two lanes
    little,     // the narrow ones between: one lane, one way
    boulevard,  // four lanes and a planted middle, where a freeway comes in
    grand       // four lanes with tracks between them, under elms
};
// Half of the roadway, and with its footpaths; both leave out the middle block.
constexpr int half_road(StreetKind k) {
    switch (k) {
        case StreetKind::tram:
        case StreetKind::mall: return 7;
        case StreetKind::car: return 3;
        case StreetKind::little: return 2;
        default: return 12;
    }
}
constexpr int half_street(StreetKind k) {
    switch (k) {
        case StreetKind::tram:
        case StreetKind::mall: return 10;
        case StreetKind::car: return 6;
        case StreetKind::little: return 4;
        default: return 15;
    }
}
constexpr bool has_tracks(StreetKind k) { return k == StreetKind::tram || k == StreetKind::mall || k == StreetKind::grand; }
inline constexpr int kTrack = 2;  // from a street's middle to the middle of each track

struct Street {
    std::string_view name;
    bool north_south;
    int line;      // its middle block: x if it runs north-south, else z
    int from, to;  // both ends included; 0 and 511 are the edges of the region
    StreetKind kind;
    int way = 0;   // 1 or -1 where traffic goes only that way
    // Middles of the lanes for cars, from the middle of the street, on either side.
    std::span<const double> lanes() const;
};
std::span<const Street> streets();

// Where streets meet. An arm is missing where a street ends.
struct Crossing {
    int x, z;
    const Street* north = nullptr;
    const Street* east = nullptr;
    const Street* south = nullptr;
    const Street* west = nullptr;
    int half_x() const;  // half of the roadway of the north-south street, at its widest
    int half_z() const;
    std::array<const Street*, 4> arms() const { return {north, east, south, west}; }
};
const std::vector<Crossing>& crossings();

// Where Elizabeth Street, Victoria Street and Royal Parade meet they go round a circle: a green island that the trams
// cross, two lanes round it, and a footpath. Distances are from the middle of the middle block.
struct Roundabout {
    int x, z;
    double island, road, path;
    bool holds(double px, double pz, double reach) const { return std::hypot(px - x, pz - z) <= reach; }
};
inline constexpr Roundabout kHaymarket{256, 60, 8.4, 17.4, 20.6};
inline bool is_roundabout(const Crossing& c) { return c.x == kHaymarket.x && c.z == kHaymarket.z; }

// The main roads that lead out of the city; no other street reaches the edge. The road outside starts at this block with the same width and height.
struct Exit {
    int x, z;  // the middle block of the street, on the region's edge
    Dir out;
    int half_road, half_street;
    int height;
    std::string_view name;
    StreetKind kind;
};
const std::vector<Exit>& exits();

// Signed distance to the water of the Yarra or the harbour; negative in the water.
double from_water(double x, double z);
// The ground of the land round about, given the plain one; `x` and `z` are in the world. Level under the city, with the
// river cut into it and led on to the sea.
double shape_ground(double x, double z, double land);
// The ways from here to neighbouring regions: the middle of the street that leads out on that side, from the corner.
int freeway_gate(Dir side);
int country_gate(Dir side, bool second);
// The same as one table for each side, in the order of Atlas::lines_of: the lower of the two country roads, the station
// before it, the freeway, the station after it, the higher country road. Where both roads are one, it is given twice.
struct GateLines {
    int low, station_low, freeway, station_high, high;
};
GateLines gate_lines(Dir side);

// Ground between streets, both corners included.
struct Block {
    int x0, z0, x1, z1;
    int width() const { return x1 - x0 + 1; }
    int depth() const { return z1 - z0 + 1; }
    bool holds(int x, int z) const { return x >= x0 && x <= x1 && z >= z0 && z <= z1; }
};
// The railway builds its station here, across Punt Road from the cricket ground; nothing else may stand on it.
inline constexpr Block kStationLand{481, 367, 511, 470};

// Trams: both tracks keep `kTrack` from these points. Stops lie at distances along them.
struct TramStop {
    std::string_view name;
    int x, z;  // the middle of the stop, on the street's middle line
};
struct TramLine {
    std::string_view name;
    std::vector<std::array<int, 2>> points;  // corners of the line, x and z
    std::vector<TramStop> stops;
};
const std::vector<TramLine>& tram_lines();
inline constexpr int kStopHalf = 8;  // half the length of a stop

}  // namespace melbourne

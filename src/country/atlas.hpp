// The map of the endless world: where cities and villages lie, and the roads between them. Every answer depends only on
// the seed and the place asked about, so two regions built at different times agree about what crosses their border.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "terrain/land.hpp"

// A ramp is one lane, driven only from its first point to its last. A rail carries two tracks.
enum class RoadKind : std::uint8_t { freeway, paved, dirt, path, ramp, rail };
// Half of the full width, including shoulders and verges that must be level.
constexpr double half_width_of(RoadKind kind) {
    switch (kind) {
        case RoadKind::freeway: return 13;
        case RoadKind::paved: return 5;
        case RoadKind::dirt: return 2.5;
        case RoadKind::path: return 1.5;
        case RoadKind::ramp: return 3.5;
        case RoadKind::rail: return 9;
    }
    return 0;
}
// Where two roads want the same ground, the lower number keeps it.
constexpr int rank_of(RoadKind kind) {
    switch (kind) {
        case RoadKind::freeway: return 0;
        case RoadKind::rail: return 1;
        case RoadKind::paved: return 2;
        case RoadKind::ramp: return 3;
        case RoadKind::dirt: return 4;
        case RoadKind::path: return 5;
    }
    return 6;
}
// The side of the road that traffic keeps to, everywhere in the world.
inline constexpr bool kDriveOnLeft = true;
// Sideways distances count to the right of the way one looks, so this turns "towards the kerb" into a side.
inline constexpr int kKerbSide = kDriveOnLeft ? -1 : 1;
// This far from a freeway's middle line runs its outer lane, where ramps leave and join.
constexpr double kOuterLane = 8.25;

enum class Carried : std::uint8_t { ground, bridge, tunnel };

struct RoadPoint {
    double x, z, height;
    double along_x, along_z;  // unit vector
    double travelled;         // blocks from the start
    Carried carried;
    double slope = 0;         // rise for each block travelled
};

struct Highway;
// A place on a road: the road and an index into its points.
struct RoadSpot {
    std::shared_ptr<const Highway> road;
    std::size_t point = 0;
};

struct Highway {
    RoadKind kind;
    std::vector<RoadPoint> points;  // about one block apart
    double x0, z0, x1, z1;          // everything it touches lies within these
    // Only for ramps: where traffic comes from and where it goes. All driving is towards the last point.
    RoadSpot from{}, to{};
};

// Where a paved road crosses a freeway. With ramps it is a full interchange; without, just a bridge.
struct Interchange {
    RoadSpot freeway, paved;
    bool over = false;  // the paved road passes above the freeway
    // Off and on for traffic going forward along the freeway, then off and on for the other way. All or none exist.
    std::array<std::shared_ptr<const Highway>, 4> ramps{};
    bool has_ramps() const { return ramps[0] != nullptr; }
};

// A rest area beside a freeway. A side's lane is one ramp that leaves the freeway, runs through and joins it again.
struct ServiceArea {
    RoadSpot freeway;
    std::array<std::shared_ptr<const Highway>, 2> lanes{};  // on its right as its points run, then on its left; null where there is none
};
constexpr double kServiceHalf = 50;    // half the length of a service area
constexpr double kServiceLane = 24;    // from the freeway's middle to the lane through it
constexpr double kServiceFar = 66;     // to its far edge

// Every railway ends in a terminus. Counted in blocks from the front of its forecourt, along the rails:
constexpr int kBuffers = 42;            // where the tracks end
constexpr int kPlatformEnd = 118;       // the far end of the platforms; the rails are level to a little beyond
constexpr int kThroatEnd = 172;         // from here on there are just the two main tracks
constexpr int kStationInCity = 58;      // how much of it lies within the city's own region
constexpr int kStationHalf = 30;        // half its width
constexpr int kCapitalStation = 36;     // from the capital's edge to the forecourt of its own terminus
constexpr double kCapitalStationZ = 414.5;
constexpr double kMainTrack = 4;        // from the middle of a railway to the middle of each of its tracks
constexpr double kCapitalParking = 88;  // from the capital's edge to the freeway's end; the old town has no cars
constexpr int kCapitalHalf = 44;       // half the width of the car park there

// What lies at the end of a country track.
enum class SightKind : std::uint8_t { viewpoint, campsite, ruin, farmstead, windmill };
struct Sight {
    SightKind kind;
    double x, z, height;
    double from_x, from_z;  // unit vector pointing back along the track
};

// The ground a sight needs, in blocks ahead of the track's end and to the right, and how far it may be off level.
struct SightGround {
    int ahead;  // from the track's end to the sight's own origin
    int u0, v0, u1, v1;
    int slope;
};
constexpr SightGround ground_of(SightKind kind) {
    switch (kind) {
        case SightKind::viewpoint: return {3, -1, -5, 8, 5, 12};
        case SightKind::campsite: return {13, -9, -12, 12, 13, 6};
        case SightKind::ruin: return {11, -8, -8, 8, 8, 9};
        case SightKind::farmstead: return {3, 0, -14, 24, 14, 9};
        case SightKind::windmill: return {3, 0, -9, 17, 9, 9};
    }
    return {};
}

// The end of the paved road by the capital, where cars must stop.
struct CapitalGate {
    double x, z, height;  // where the capital's own road ends
};

// A rectangle of ground in the world, both corners included.
struct Footprint {
    double x0, z0, x1, z1;
};

enum class Character : std::uint8_t { old_town, glass, brick, sandstone, garden };

struct CitySite {
    int region_x, region_z;
    double x, z;  // the middle
    int ground;   // cities stand on level ground
    Character character;
};

struct Village {
    double x, z;
    double ground;
};

enum class Climate : std::uint8_t { mild, dry, cold };

class Atlas {
public:
    explicit Atlas(std::uint64_t seed);

    double ground(double x, double z) const;  // the land, levelled where a city stands
    Climate climate(double x, double z) const;
    double warmth(double x, double z) const;  // the smooth number behind the climate, about 0.2 to 0.8
    std::optional<CitySite> city(int region_x, int region_z) const;
    std::optional<Village> village(int region_x, int region_z) const;
    // Every road that touches this region, widest first.
    std::vector<std::shared_ptr<const Highway>> roads(int region_x, int region_z) const;
    // A freeway has at most one of each, and both lie within the region it crosses.
    std::optional<Interchange> junction(int region_x, int region_z) const;
    std::optional<ServiceArea> service_area(int region_x, int region_z) const;
    std::vector<Sight> sights(int region_x, int region_z) const;
    CapitalGate capital_gate(bool east) const;
    double capital_station_height(bool east) const;  // of the forecourt
    // What is built beside this region's roads at fixed places: rest areas, stations, the capital's car park and the
    // sights at the ends of tracks. Anything else that wants land must keep clear of it, as it must of the roads.
    std::vector<Footprint> built_up(int region_x, int region_z) const;
    std::uint64_t seed() const { return seed_; }

private:
    using RoadPtr = std::shared_ptr<const Highway>;
    struct Node {
        double x, z, height;
        double away_x = 0, away_z = 0;  // the direction a road must leave in, if it matters
    };
    // A place the middle line passes through, and its direction there; without one it heads for the next place.
    struct Knot {
        double x, z;
        double along_x = 0, along_z = 0;
    };
    // The height a road must have at a place, or nothing.
    using Pins = std::function<std::optional<double>(double x, double z)>;
    struct Profile {
        double from, to;
        double grade;
        Pins pins;
        std::vector<RoadPtr> pass_under;
        // Where the road should be nearly level: around these places, this far. Given up if the ends are too far apart.
        std::vector<Knot> gentle{};
        double gentle_reach = 0;
    };
    // The one freeway that crosses a region, and how the region's paved road gets past it.
    struct Through {
        RoadPtr road;
        bool east;                 // runs west to east
        std::size_t crossing = 0;  // index of the point where the paved road crosses
        std::size_t rest = 0;      // and of the middle of a service area
        int village_side = 0;      // -1 or 1 across the freeway; 0 without a village
    };
    // How far along its region a freeway is crossed, and where people rest beside it.
    struct Stops {
        double crossing, rest;
    };
    Stops stops(int region_x, int region_z, bool east) const;
    struct Crossing {
        bool over;
        double height;
    };
    std::optional<CitySite> find_city(int region_x, int region_z) const;
    std::optional<Village> find_village(int region_x, int region_z) const;
    std::optional<Through> through(int region_x, int region_z) const;
    std::optional<Crossing> crossing(const Through& freeway) const;
    // The road from this region towards its eastern (or southern) neighbour; null if there is none.
    RoadPtr freeway(int region_x, int region_z, bool east) const;
    RoadPtr country_road(int region_x, int region_z, bool east) const;
    RoadPtr railway(int region_x, int region_z) const;
    RoadPtr capital_railway(int region_x, int region_z) const;
    bool open_stations(Highway& rails) const;
    // How far above (or below) the rails the village's road crosses them; 0 on the level. Nothing if it cannot.
    std::optional<double> crosses_rail(const Through& freeway, const Highway& rails) const;
    double road_over_rail(const Through& freeway, const Highway& rails) const { return crosses_rail(freeway, rails).value_or(0); }
    RoadPtr capital_road(bool east) const;
    std::vector<RoadPtr> tracks(int region_x, int region_z) const;
    std::vector<RoadPtr> ramps(int region_x, int region_z) const;
    RoadPtr ramp(const RoadSpot& freeway, const RoadSpot& paved, int travel, bool leaving, double longest) const;
    RoadPtr service_lane(const RoadSpot& freeway, int travel) const;
    std::optional<Node> country_node(int region_x, int region_z, Node towards) const;
    std::vector<RoadPtr> freeways_near(int region_x, int region_z) const;
    RoadPtr lay(RoadKind kind, const std::vector<Knot>& knots, const Profile& profile, std::uint64_t noise, double bend) const;
    // Fills in everything about a road that follows from its points' places and heights.
    void finish(Highway& road) const;

    std::uint64_t world_seed_;
    std::uint64_t seed_;
    Land land_;
    // Remembered answers; they never change what is returned.
    using Key = std::pair<std::pair<int, int>, int>;
    mutable std::map<std::pair<int, int>, std::optional<CitySite>> cities_;
    mutable std::map<std::pair<int, int>, std::optional<Village>> villages_;
    mutable std::map<Key, RoadPtr> made_;
    mutable std::map<std::pair<int, int>, RoadPtr> railways_, capital_railways_;
    mutable std::map<std::pair<int, int>, std::vector<RoadPtr>> ramps_, tracks_;
    mutable std::map<std::pair<int, int>, std::vector<Sight>> sights_;
    mutable std::map<bool, CapitalGate> gates_;
};

// The grand station at each end of a railway. It lies across the border between a city and the country beside it, so
// both regions build it from the same numbers and each keeps the part that is its own.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "core/world.hpp"
#include "country/atlas.hpp"
#include "country/train.hpp"

// One of a station's four tracks. Sideways distances are to the right of someone who looks away from the city.
struct StationTrack {
    double beside;                    // its middle, along the platforms: -16, -4, 4 or 16
    std::optional<TrainKind> stands;  // the train built there as blocks; nothing if the track is free for a moving one
    // Its middle this far from the front of the forecourt. The outer tracks swing in through the throat until they
    // run together with the main track on their side, at 4 or -4, by kThroatEnd - 4.
    double at(int u) const;
};

struct Terminus {
    std::shared_ptr<const Highway> rails;
    bool at_end;       // it stands at the last point of the rails rather than the first
    int x, z;          // the middle of the forecourt's front edge; distances below are counted from here, along the rails
    Dir ahead;         // away from the city
    int street;        // height of the forecourt's surface
    Character look;    // of its city
    std::uint64_t seed;

    const RoadPoint& point(int u) const;      // of the rails, u blocks from the front
    int track(int u) const;                   // height of the ballast there
    int covered_from() const;                 // from here on the tracks lie in a tunnel; kThroatEnd if they never do
    // From -16 to 16. On each side one of the two is free, so one train can arrive while another leaves.
    // Trains stop with their first block at kBuffers + 2; the tracks are straight and level up to kPlatformEnd.
    std::array<StationTrack, 4> tracks() const;
    int depth() const { return track(kBuffers) - street; }  // rails below the street are negative
};

// Every terminus that reaches into this region.
std::vector<Terminus> termini_near(const Atlas& atlas, int region_x, int region_z);
// Rails near a terminus are drawn by the terminus itself, with two more tracks beside them.
bool in_terminus(const Highway& rails, double travelled);
// Middle of the outer tracks: beside the platforms, then swinging in until they join the main ones.
double outer_track(int u);

// The land must be level with the street round it. Builds only what lies in this world's region.
void build_terminus(World& world, const Terminus& terminus);
// For a city's region: all of its stations.
void build_termini(World& world, const Atlas& atlas);

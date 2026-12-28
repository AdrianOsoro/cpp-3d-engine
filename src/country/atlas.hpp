// The map of the endless world: where cities and villages lie, and the roads between them. Every answer depends only on
// the seed and the place asked about, so two regions built at different times agree about what crosses their border.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "country/rivers.hpp"
#include "terrain/land.hpp"

enum class RoadKind : std::uint8_t { freeway, paved, dirt, path };
// Half of the full width, including shoulders and verges that must be level.
constexpr double half_width_of(RoadKind kind) {
    switch (kind) {
        case RoadKind::freeway: return 13;
        case RoadKind::paved: return 5;
        case RoadKind::dirt: return 2.5;
        case RoadKind::path: return 1.5;
    }
    return 0;
}

enum class Carried : std::uint8_t { ground, bridge, tunnel };

struct RoadPoint {
    double x, z, height;
    double along_x, along_z;  // unit vector
    double travelled;         // blocks from the start
    Carried carried;
};

struct Highway {
    RoadKind kind;
    std::vector<RoadPoint> points;  // about one block apart
    double x0, z0, x1, z1;          // everything it touches lies within these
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
    Atlas(const Atlas&) = delete;  // the rivers look back at it
    Atlas& operator=(const Atlas&) = delete;

    double ground(double x, double z) const;  // the land, levelled where a city stands, with the beds and valleys of rivers
    std::optional<Volcano> volcano(double x, double z) const { return land_.volcano(x, z); }
    const Rivers& rivers() const { return rivers_; }
    // The height of the water that covers this place, of a river, a lake or the sea.
    std::optional<int> water(double x, double z) const;
    Climate climate(double x, double z) const;
    std::optional<CitySite> city(int region_x, int region_z) const;
    std::optional<Village> village(int region_x, int region_z) const;
    // Every road that touches this region, widest first.
    std::vector<std::shared_ptr<const Highway>> roads(int region_x, int region_z) const;
    std::uint64_t seed() const { return seed_; }

private:
    double dry_ground(double x, double z) const;  // before rivers
    bool near_city(double x, double z) const;
    using RoadPtr = std::shared_ptr<const Highway>;
    struct Node {
        double x, z, height;
    };
    std::optional<CitySite> find_city(int region_x, int region_z) const;
    // The road from this region towards its eastern (or southern) neighbour; null if there is none.
    RoadPtr freeway(int region_x, int region_z, bool east) const;
    RoadPtr country_road(int region_x, int region_z, bool east) const;
    std::vector<RoadPtr> tracks(int region_x, int region_z) const;
    std::optional<Node> country_node(int region_x, int region_z, Node towards) const;
    std::vector<RoadPtr> freeways_near(int region_x, int region_z) const;
    RoadPtr lay(RoadKind kind, Node from, Node to, std::uint64_t noise, double bend, double grade, const std::vector<RoadPtr>& pass_under) const;

    std::uint64_t seed_;
    Land land_;
    Rivers rivers_;
    // Remembered answers; they never change what is returned.
    mutable std::map<std::pair<int, int>, std::optional<CitySite>> cities_;
    mutable std::map<std::pair<std::pair<int, int>, int>, RoadPtr> made_;
};

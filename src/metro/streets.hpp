// Street plans for modern cities other than the plain grid, as data that the generator, the traffic and the people on
// the pavements all read, so that they cannot disagree. A plan is a graph of streets with centre lines, an answer for
// every column of the region (road, pavement, zebra ...), and rectangular plots between the streets.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "city/plan.hpp"
#include "core/world.hpp"
#include "country/atlas.hpp"

namespace cityplan {

// Every plan meets the roads outside at the same twelve gates: on each side of the region the boulevard in the middle
// and a street this far to either side of it.
inline constexpr double kGateAside = 128;
inline constexpr double kCentre = region_size / 2 + 0.5;  // true middle of the boulevards

enum class NodeKind : std::uint8_t { gate, crossing, signals };
enum class StreetClass : std::uint8_t { boulevard, street };

// Positions in this file count from the region's north-west corner, in blocks; .5 is the middle of a block.
struct Node {
    double x, z;
    NodeKind kind;
    std::vector<int> arms;  // indices into StreetGraph::arms, clockwise from north
};

struct Edge {
    int from, to;  // nodes
    StreetClass kind;
    bool bridge = false;
    std::vector<Point> middle;      // about a block apart, from node to node
    std::vector<double> travelled;  // blocks from the start
    double length() const { return travelled.back(); }
    struct Place {
        double x, z, along_x, along_z;
    };
    Place at(double distance) const;
};

// The end of a street at a crossing.
struct Arm {
    int node, edge;
    bool at_start;      // the crossing lies at the edge's first point
    double angle;       // of the way out of the crossing, clockwise from north, 0 to 2 pi
    double clear;       // from the node to where this road is clear of the others
    double stop;        // from the node to where vehicles wait, beyond the zebra crossing
};
inline constexpr double kZebraFrom = 0.5, kZebraTo = 3.5, kStopAfter = 4.7;  // beyond Arm::clear

struct Widths {
    double road, kerb;          // half of the roadway, and with its pavements
    std::array<double, 2> lanes;  // distances from the middle; streets have only the first
    int lane_count;
    double walk;                // where people walk
};
constexpr Widths widths_of(StreetClass kind) {
    return kind == StreetClass::boulevard ? Widths{12.5, 15.5, {4.0, 8.0}, 2, 14.0} : Widths{3.5, 6.5, {2.0, 0.0}, 1, 6.0};
}

struct StreetGraph {
    std::vector<Node> nodes;
    std::vector<Edge> edges;
    std::vector<Arm> arms;
};

enum class Surface : std::uint8_t { open, road, line, median, zebra, stop, pavement, forecourt, plot };

enum class Zone : std::uint8_t { centre, inner, outer, edge };
// A rectangle to build on. The forecourt before its front joins it to the pavement.
struct Area {
    int x0, z0, x1, z1;  // both ends included
    Dir front;
    Zone zone;
    int edge;            // the street it faces
    int width() const { return front == Dir::north || front == Dir::south ? x1 - x0 + 1 : z1 - z0 + 1; }
    int depth() const { return front == Dir::north || front == Dir::south ? z1 - z0 + 1 : x1 - x0 + 1; }
};

struct CityStreets {
    StreetPlan plan;
    StreetGraph graph;
    Map<Surface> surface;
    std::vector<Area> areas;
};
// Not for StreetPlan::grid, which metro/layout.hpp describes. `seed` is Atlas::seed().
CityStreets city_streets(const CitySite& site, std::uint64_t seed);

// A stretch of pavement with nothing on it but walkers, for stops, stalls and road works: straight enough for a bench,
// clear of crossings, corners and the lamps of the generator.
struct Pavement {
    int edge;
    bool right;         // of the edge's own direction
    double from, to;    // along the edge
    double x, z;        // the middle of the stretch, on the row next to the kerb
    double along_x, along_z;
    Dir road;           // roughly where the road is, seen from here
};
std::vector<Pavement> free_pavement(const StreetGraph& graph, double least_length = 6);

// Where the generator puts lamps and street trees; free_pavement() lies between them.
struct Post {
    double x, z;
    Dir road;
    bool tree;
};
std::vector<Post> street_posts(const StreetGraph& graph);

// Used by every plan: sorts the arms round each node and works out where the roads part.
void finish_graph(StreetGraph& graph);
// Used by every plan: a street along these points.
Edge make_edge(int from, int to, StreetClass kind, std::vector<Point> through);
StreetGraph ring_city();  // two ring roads, the boulevard cross and four diagonals

}  // namespace cityplan

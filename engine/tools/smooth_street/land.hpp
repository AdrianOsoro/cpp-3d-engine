// The ground of the street: how high it lies, where the roadway, the footpaths, the tram stops and the railway yard are, and the mesh of all of it without gaps.
//
// How: the ground is a net of squares along the streets. At its knots stands how far away the edge of each kind of ground is, and every square through which such an edge
// goes is cut along it. So kerbs are as straight and round as the map has them, neighbours share their points, and nothing lies over something else.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "engine/tools/smooth_street/map_cut.hpp"
#include "engine/tools/smooth_street/outline.hpp"
#include "engine/tools/smooth_street/solid.hpp"

namespace street {

inline constexpr double kKerbHigh = 0.14;       // of the footpath over the roadway
inline constexpr double kStopHigh = 0.29;       // of a tram stop over the roadway
inline constexpr double kYardHigh = 4.2, kPlatformHigh = 5.25;  // above the sea: the railway's gravel, and its platforms
inline constexpr double kBankHigh = 2.1, kRiverHigh = 0.35;

// The fine ground reaches so far, along Flinders Street and along Swanston Street; round it lies a wider net as far as the map was cut, see outskirts.cpp.
inline constexpr double kNearWest = -290, kNearEast = 290, kNearNorth = -230, kNearSouth = 300;
inline constexpr double kOuterWest = -980, kOuterEast = 920, kOuterNorth = -780, kOuterSouth = 820;

// Its meshes come in squares of this size, numbered row by row from the north-west.
inline constexpr double kTileWide = 40;
inline constexpr int kTilesAcross = 15, kTilesDown = 14;
Point corner_of_tile(int tile);  // the least of it along the two streets
struct Ground {
    int tile = 0;
    Solid solid;
};

// A street's middle line, and how far its kerb is from there.
struct Roadway {
    std::string name;
    Line line;
    double half = 0;
    int lanes = 0;
    bool one_way = false;
    Point least{}, most{};  // the corners of the field in which all of it lies
};

class Land {
public:
    explicit Land(const MapCut& cut);
    Land(const Land&) = delete;  // it points into itself
    Land& operator=(const Land&) = delete;

    // Of the footpaths, or of where they would be: under houses, and over the river where the bridge is.
    double height(Point at) const;
    double road_height(Point at) const;  // it is arched, so that the rain runs to its gutters
    double to_road(Point at) const;   // metres to its edge, below 0 on it
    const std::vector<Roadway>& roads() const { return roads_; }
    const std::vector<Line>& tracks() const { return tracks_; }    // of trams: the middle of each
    const std::vector<Line>& stops() const { return stops_; }      // where one waits for them
    const std::vector<Line>& platforms() const { return platforms_; }  // of the trains, in the open
    const std::vector<Line>& rails() const { return rails_; }          // of the trains, in the open

    // In pieces of some tens of metres, so that what nobody sees is not drawn.
    std::vector<Ground> meshes() const;
    // How far the edges of the kinds of ground are from there, as the mesh has them: below 0 inside.
    struct Under {
        float stop, road, tram, square, lawn;
    };
    Under under(Point at) const;
    double level(Point at) const;  // of the ground itself there: of the yard, the bank or the street
    double outer_level(Point at) const;  // the same beyond the fine ground: what stands there says how high it is, and at the edge the two meet

private:
    enum Field : std::uint8_t { kBridge, kLow, kRiver, kYard, kPlatform, kStop, kRoad, kTram, kSquare, kLawn, kHouse, kFields };
    struct Knot {  // a point of the net, and how far each edge is from it
        Point at;
        std::array<float, kFields> to{};
    };
    using Cut = std::vector<Knot>;

    void find_heights(const MapCut& cut);
    void find_ways(const MapCut& cut);
    void frame_ways();
    void find_knots(const MapCut& cut);
    void lay(Solid& to, const std::array<Knot, 3>& corners) const;
    void lay_street(Solid& to, const Cut& piece) const;
    void lay_low(Solid& to, const Cut& piece) const;
    // What of it is inside the edge (below 0), and what outside. Where it is cut, a wall goes down from the higher to the lower.
    static std::array<Cut, 2> split(const Cut& piece, Field by);
    void wall(Solid& to, Stuff stuff, const Cut& inside, Field by, double low_by, double low, double high_by, double high) const;
    void lay_flat(Solid& to, Stuff stuff, const Cut& piece, double by, double level, bool arched = false) const;
    static float road_edge(const Knot& k);

    std::vector<Roadway> roads_;
    std::vector<Roadway> beds_;  // one for each track
    std::map<std::pair<int, int>, std::vector<const Roadway*>> near_;  // of both, by fields of 50 m
    std::vector<Line> tracks_, stops_, platforms_, rails_, lawns_, houses_;
    Line square_, bridge_, low_, river_, yard_;
    std::vector<float> heights_;
    std::vector<std::pair<Point, double>> feet_;  // of the houses beyond the fine ground
    std::vector<Knot> knots_;
};

int tile_at(Point at);  // whichever that place is in; -1: none
// Rails, and the lines on the road where no picture of the ground has them.
Solid road_marks(const Land& land, const std::function<bool(Point)>& is_painted_there);

}  // namespace street

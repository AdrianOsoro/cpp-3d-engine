// The ground of the street: how high it lies, where the roadway, the footpaths, the tram stops and the railway yard are, and the mesh of all of it without gaps.
//
// How: the ground is a net of squares along the streets. At its knots stands how far away the edge of each kind of ground is, and every square through which such an edge
// goes is cut along it. So kerbs are as straight and round as the map has them, neighbours share their points, and nothing lies over something else.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "engine/tools/smooth_street/map_cut.hpp"
#include "engine/tools/smooth_street/outline.hpp"
#include "engine/tools/smooth_street/solid.hpp"

namespace street {

inline constexpr double kKerbHigh = 0.14;       // of the footpath over the roadway
inline constexpr double kStopHigh = 0.29;       // of a tram stop over the roadway
inline constexpr double kYardHigh = 4.2, kPlatformHigh = 5.25;  // above the sea: the railway's gravel, and its platforms
inline constexpr double kBankHigh = 2.1, kRiverHigh = 0.35;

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

    // Of the footpaths, or of where they would be: under houses, and over the river where the bridge is.
    double height(Point at) const;
    double road_height(Point at) const { return height(at) - kKerbHigh; }
    double to_road(Point at) const;   // metres to its edge, below 0 on it
    const std::vector<Roadway>& roads() const { return roads_; }
    const std::vector<Line>& tracks() const { return tracks_; }    // of trams: the middle of each
    const std::vector<Line>& stops() const { return stops_; }      // where one waits for them
    const std::vector<Line>& platforms() const { return platforms_; }  // of the trains, in the open
    const std::vector<Line>& rails() const { return rails_; }          // of the trains, in the open

    // In pieces of some tens of metres, so that what nobody sees is not drawn.
    std::vector<Solid> meshes() const;
    // A plain ground that goes on from the edge of those, so that the city does not end in the air.
    Solid far() const;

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
    void lay_flat(Solid& to, Stuff stuff, const Cut& piece, double by, double level) const;

    std::vector<Roadway> roads_;
    std::vector<Roadway> beds_;  // one for each track
    std::vector<Line> tracks_, stops_, platforms_, rails_, lawns_, houses_;
    Line square_, bridge_, low_, river_, yard_;
    std::vector<float> heights_;
    std::vector<Knot> knots_;
};

// Lines on the road, rails, and what else lies on the ground.
Solid road_marks(const Land& land);

}  // namespace street

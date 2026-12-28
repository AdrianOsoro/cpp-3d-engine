// Where vehicles and people move on the streets of the real map. The streets are painted from these same numbers, so wheels
// and paint agree. Everything follows from the tile and the way alone, the same from both sides of a region's border.
//
// `along` counts blocks from a way's first point. `side` counts blocks from its middle line, positive on the right when
// looking along the points. Traffic keeps left: forward lanes have the smaller sides.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "real/tile.hpp"

namespace real {

struct Survey;

struct TrafficLane {
    float middle = 0, width = 0;
    bool forward = true;
    std::string turns;  // the map's words for the arrows on it: "left;through"; may be empty
};
struct Strip {
    float from = 0, to = 0;  // sides, from < to; both 0: there is none
    bool exists() const { return to > from; }
};
struct CrossSection {
    std::vector<TrafficLane> lanes;  // from left to right
    std::vector<float> tracks;       // middles of tram tracks that run in the roadway (only where the map draws no track of its own)
    float kerb_left = 0, kerb_right = 0;  // the roadway's edges
    Strip parked_left, parked_right;
    Strip footpath_left, footpath_right;  // beyond the kerb and any grass
};
// Without the gentle change of width near the ends of a way; see StreetPlan::half_width.
CrossSection cross_section(const Way& way);

enum class Wait : std::uint8_t { none, give_way, stop_sign, lights };
struct ArmEnd {
    std::int64_t node = 0, way = 0;
    float node_at = 0;       // the shared node, along the way
    float stop_at = -1;      // the stop line, along the way; below 0: nobody arrives here or nobody must wait
    float clear_at = 0;      // from here on to the node lies the junction itself
    int outward = 1;         // +1: the way leaves the node in the direction of its points; vehicles that arrive drive the other way
    Wait wait = Wait::none;  // none with stop_at < 0: this arm has the right of way
    bool walk = false;       // a crossing for people lies between clear_at and stop_at
};
struct JunctionShape {
    std::int64_t node = 0;
    int cluster = 0;         // junctions of divided roads that belong together have the same number within one tile
    Metres at;
    std::vector<ArmEnd> arms;
    std::vector<Metres> outline;  // round the nodes: both kerbs of each arm where it opens
    bool lights = false, roundabout = false;
};

class StreetPlan {
public:
    explicit StreetPlan(const Tile& tile);  // the tile must outlive this
    explicit StreetPlan(std::shared_ptr<const Survey> survey);

    // The y that feet and wheels stand on, in half blocks of the world; `index` counts the tile's ways. On the ground it follows
    // the land below that very place, on bridges and in tunnels the middle line.
    double surface(std::size_t index, float along, float side) const;
    Metres place(std::size_t index, float along, float side) const;
    float half_width(std::size_t index, float along) const;
    float length(std::size_t index) const;
    const std::vector<JunctionShape>& junctions() const { return junctions_; }

private:
    void find_junctions();
    std::shared_ptr<const Survey> survey_;
    std::vector<int> course_of_;  // for each way of the tile; -1: it is not built
    std::vector<JunctionShape> junctions_;
};

// Metres above the sea to half blocks: what is painted and what is walked on round in the same way.
int half_blocks(float metres);
// The height in the world on which something stands that rests on this many half blocks.
double feet_at(int halves);
// Roadways lie half a block below their kerb.
inline constexpr int kKerbHalves = 1;
bool has_kerb(const Way& way);

}  // namespace real

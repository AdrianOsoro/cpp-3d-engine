// The lanes that vehicles follow, and how they join. It grows region by region as players come near; what is already
// there never changes where a vehicle could be.
#pragma once

#include <future>
#include <map>
#include <optional>
#include <memory>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

#include "city/plan.hpp"
#include "country/atlas.hpp"
#include "life/orders.hpp"
#include "life/tracks.hpp"
#include "life/vehicles.hpp"

using RegionKey = std::pair<int, int>;
RegionKey region_of(double x, double z);

struct Pose {
    Spot at;
    double along_x = 0, along_z = 1;
};

// A line that something can move along, about one point for each block.
struct Path {
    std::vector<Spot> points;
    std::vector<double> travelled;  // blocks from the first point

    void add(const Spot& p);
    double length() const { return travelled.empty() ? 0 : travelled.back(); }
    Pose at(double distance) const;  // carries on straight beyond the ends
    std::size_t index_at(double distance) const;
};

// A smooth curve from one pose to another, and half a circle back to the lane beside.
void add_curve(Path& path, const Pose& from, const Pose& to);
Path half_circle(const Pose& start, const Pose& goal);

struct Lane {
    Path path;
    double begin = 0, end = 0;  // the part in use; the rest lies within a junction
    Way way = Way::street;
    int number = 0;             // 0 is the lane nearest the middle of the road
    std::vector<float> limit;   // speed at each point, lower in bends
    int junction = -1;          // at its end; -1 while that is not known yet
    std::vector<int> turns;     // lanes across the junction that start here
    // Only for a turn, which is a lane across a junction:
    int from = -1, to = -1;
    double radius = 1e9;        // of its tightest bend
    double bend = 0;            // degrees between its ends
    int north_south = -1;       // which signal it obeys: 1 north-south, 0 east-west, -1 none
    int rank = 0;               // whoever has a higher one gives way to those with a lower one
    bool real = false;          // on a street of the real map
    std::optional<RegionKey> hands_to;  // the region where it goes on
    std::vector<double> stops;  // where the front of a tram stands at a stop
    double trams_apart = 280;   // of a track: how far one tram follows the other, in blocks
    int turns_back = -1;        // at its end a tram drives back over the same track, along this lane
    bool closed = false;        // something stands on it
    std::vector<std::pair<double, double>> walked;  // of a track: where people walk over it, so no tram waits there
    bool leads_nowhere = false; // it, and all to which it leads, ends where the next region has no road

    bool is_turn() const { return from >= 0; }
    float limit_at(double distance) const { return limit[path.index_at(distance)]; }
};

struct Junction {
    Spot at;
    std::vector<int> turns;
    bool signals = false;
    bool flows = false;     // one road that goes on, so nobody waits
    bool boulevard_ns = false, boulevard_ew = false;
    double head_start = 0;  // seconds into its round of signals when the world begins
    RegionKey region;
    std::vector<int> near;  // other junctions whose turns come in the way of its own

    int phase(double time) const;
    double left_in_phase(double time) const;
};

// A piece of lane where a vehicle can be put.
struct Stretch {
    int lane;
    double from, to;
    Spot middle;
};

class RealRoads;
struct RoadPlan;
struct WalkPlan;
struct WorkPlan;

class Network {
public:
    // With the roads of the real map there is nothing of the invented world.
    explicit Network(std::uint64_t seed, std::shared_ptr<const RealRoads> real = nullptr);
    ~Network();
    bool is_real() const { return real_ != nullptr; }
    const RealRoads* real_roads() const { return real_.get(); }
    const WalkPlan* walks(RegionKey region) const;  // of the real map; null where there is none
    const WorkPlan* work(RegionKey region) const;   // the same for people at work
    // Works out a region in the background; true once add_region will not have to wait for that.
    bool prepare(RegionKey region);

    void add_region(RegionKey region);
    bool has(RegionKey region) const { return regions_.contains(region); }

    const std::vector<Lane>& lanes() const { return lanes_; }
    const std::vector<Junction>& junctions() const { return junctions_; }
    const Tracks& tracks() const { return tracks_; }
    const std::vector<Stretch>& stretches(RegionKey region) const;
    const std::vector<int>& junctions_in(RegionKey region) const;
    // Could a vehicle on one of these turns touch one on the other? A long one needs a bend to itself.
    bool in_conflict(int turn, int other, bool long_vehicle) const;
    // Is there a bridge over water, or its pillars, within some 16 blocks?
    bool near_bridge(double x, double z) const;

    const Atlas& atlas() const { return atlas_; }
    const CityPlan& capital() const { return *capital_; }
    bool has_capital() const { return capital_ != nullptr; }
    const std::vector<std::shared_ptr<const Highway>>& roads(RegionKey region) const;
    static bool is_old_town(RegionKey region) { return region == RegionKey{0, 0}; }

private:
    struct Line {
        Way way;
        std::vector<double> lanes;  // distances from the middle
        Path middle;
        double speed;
        std::vector<int> made;      // its lanes
    };
    // One end of a line, waiting to be joined to others.
    struct LooseEnd {
        int line;
        bool at_start;
        Spot at;
        std::vector<int> arriving, leaving;  // lanes, by number
        double trim = 0;
    };

    void add_real_region(RegionKey region, RoadPlan plan);
    void find_near(std::size_t first);
    void find_ends();
    void add_streets(RegionKey region, const CitySite& site);
    void add_line(Line line);
    void add_span(int line, std::size_t first, std::size_t last, bool start_is_loose, bool end_is_loose);
    int add_lane(Lane lane);
    void leave_loose(LooseEnd end);
    void join(std::vector<LooseEnd> ends, RegionKey region);
    void turn_round(int junction, int from, int to);
    int add_turn(int junction, int from, int to, Path path, int north_south);
    double closest(const Line& line, const Spot& p, double skip_from_start, double skip_from_end) const;

    std::uint64_t world_seed_, seed_;
    std::shared_ptr<const RealRoads> real_;
    std::map<RegionKey, std::future<RoadPlan>> coming_;
    std::map<RegionKey, std::unique_ptr<WalkPlan>> walks_;
    std::map<RegionKey, std::unique_ptr<WorkPlan>> work_;
    std::map<std::tuple<std::int64_t, int, int>, int> handed_over_, taken_over_;  // lanes that end and begin where a region does
    Atlas atlas_;
    std::unique_ptr<CityPlan> capital_;
    std::set<RegionKey> regions_;
    std::set<std::tuple<int, int, int, int, int, int>> known_roads_;
    std::vector<Line> lines_;
    std::vector<Lane> lanes_;
    std::vector<Junction> junctions_;
    Tracks tracks_;
    std::vector<LooseEnd> loose_;
    std::map<RegionKey, std::vector<Stretch>> stretches_;
    std::map<RegionKey, std::vector<int>> junctions_by_region_;
    std::map<RegionKey, std::vector<std::shared_ptr<const Highway>>> roads_;
    std::set<std::pair<int, int>> bridges_;
};

// Height of a road's surface for feet and hooves, which go up and down its half steps.
double step_height(double road_height);

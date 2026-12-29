// The railway tracks of the real map: where they run, which of them trains use in which direction, and the ways through.
// It grows region by region like the roads, but needs only a region's tile, so tracks are known far beyond what anyone sees.
#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "life/network.hpp"

namespace real {
struct Tile;
}

// What one region knows about the tracks. A track is given whole, but its heights only where it lies in that region.
struct RailPlan {
    struct Track {
        std::int64_t id = 0;
        std::string name;
        bool one_way = false, tunnel = false;
        double speed = 11;                                // blocks a second
        double length = 0;
        std::vector<Spot> points;                         // evenly spaced, about one for each block; y is NaN outside the region
        std::vector<std::pair<int, std::int64_t>> nodes;  // where others may join: the nearest point, and the map's number
    };
    struct Platform {
        std::int64_t track = 0;
        int from = 0, to = 0;  // points of the track
        int side = -1;         // -1: on the left as the points run, 1: on the right
        std::string station, number;
    };
    std::vector<Track> tracks;
    std::vector<Platform> platforms;
};
RailPlan plan_rails(const real::Tile& tile);

// A stretch of track in the direction of travel; `from` may be larger than `to`.
struct Leg {
    int track = 0, from = 0, to = 0;
    friend bool operator==(const Leg&, const Leg&) = default;
};

struct RailStop {
    double front = 0;  // where the front of the train stands
    int side = -1;     // of the platform, -1 on the left
    std::string station, number;
};

// The way of one train, from where the known tracks begin to where they end.
struct Route {
    std::vector<Leg> legs;
    Path path;
    std::vector<double> limit;   // for the front at each point; the rest of the train and the brakes are thought of
    std::vector<RailStop> stops;
    std::vector<double> halts;   // where its front may wait without standing in anyone's way; the stops are among them
    std::string line;
};

class RailNet {
public:
    // Takes in what a region knows; nothing is decided before settle(), once all that belongs together is here.
    void add_region(RegionKey region, const RailPlan& plan);
    bool has(RegionKey region) const { return regions_.contains(region); }
    // Decides anew which way trains use each track, and finds the lines. Trains that are under way keep theirs: they are
    // carried on to where the known tracks end now.
    void settle(std::vector<std::vector<Leg>>& under_way);

    // The ways through, each from one end of the known tracks to another; every track is used in one direction only.
    const std::vector<std::vector<Leg>>& lines() const { return lines_; }
    Route route(const std::vector<Leg>& legs, double train_length) const;
    const RailPlan::Track& track(int index) const { return tracks_[static_cast<std::size_t>(index)]; }
    // Blocks to the middle of the nearest track that lies about as high as this place, or a safe step less than that when
    // there is none near.
    double to_track(const Spot& at, double height) const;
    // Stations and platforms on the known tracks, "Flinders Street 5".
    std::set<std::string> platform_names() const;

    // Trains on tracks closer than this touch.
    static constexpr double kClear = 3.3, kAbove = 5;

private:
    struct Edge {
        int track = 0, from = 0, to = 0;  // from < to
        std::int64_t a = 0, b = 0;        // nodes; 0: the known part ends here
        int heading = 0;                  // 1 along the points, -1 against them, 0 not decided
        bool used = false;
        const RailPlan::Platform* platform = nullptr;
    };
    using Hop = int;  // an edge and a direction: 2 * edge, and 1 more for against the points

    void cut();
    void carry_on(std::vector<Leg>& legs);
    void find_headings();
    void find_lines();
    std::vector<Hop> next(Hop hop) const;
    std::vector<Hop> before(Hop hop) const;
    std::pair<double, double> facing(Hop hop, bool at_its_end) const;
    bool allowed(Hop hop) const;
    bool opens(Hop hop, bool at_its_end) const;               // the known tracks end there
    std::vector<Hop> cheapest(Hop start, bool forward) const;  // to an open end; empty if there is none
    void use(const std::vector<Hop>& hops);
    std::vector<Leg> legs_of(const std::vector<Hop>& hops) const;

    std::set<RegionKey> regions_;
    std::vector<RailPlan::Track> tracks_;
    std::map<std::int64_t, int> index_;
    std::map<std::pair<std::int64_t, int>, RailPlan::Platform> platforms_;
    std::vector<Edge> edges_;
    std::map<std::int64_t, std::vector<int>> at_node_;
    std::map<std::pair<int, int>, std::vector<std::pair<int, int>>> cells_;  // by place: edge and point
    std::vector<int> uses_;
    std::vector<std::vector<Leg>> lines_;
};

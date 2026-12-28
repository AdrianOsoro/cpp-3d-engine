// Where trams come in the way of other traffic: junctions and lanes that a track crosses, and stretches on which a track
// and a lane lie on each other. It grows with the network and never forgets.
#pragma once

#include <map>
#include <vector>

struct Lane;
struct Junction;

// A stretch of track that a tram may only enter once it has the crossing to itself.
struct TrackCrossing {
    // A junction's number, or -1 - the number of a lane that the track cuts across.
    int key = 0;
    double from = 0, to = 0;   // along the track
    std::vector<int> turns;    // across that junction, that come in its way
    double lane_from = 0, lane_to = 0;  // along the lane
};

// A track and a lane that lie on each other, both going the same way: there one stays behind the other.
struct SharedStretch {
    int other = 0;             // the lane, or the track
    double from = 0, to = 0;   // where they lie on each other, along this one
    double shift = 0;          // what to add for the place along the other one
};

class Tracks {
public:
    // Looks at the lanes from this number on.
    void add(const std::vector<Lane>& lanes, const std::vector<Junction>& junctions, std::size_t first);

    const std::vector<TrackCrossing>& crossings(int track) const;
    const std::vector<SharedStretch>& shared(int lane) const;
    // Where tracks cut across this lane, outside junctions: from where to where.
    const std::vector<std::pair<double, double>>& cuts(int lane) const;

private:
    void compare(const std::vector<Lane>& lanes, const std::vector<Junction>& junctions, int track, int other);
    std::map<int, std::vector<TrackCrossing>> crossings_;
    std::map<int, std::vector<SharedStretch>> shared_;
    std::map<int, std::vector<std::pair<double, double>>> cuts_;
};

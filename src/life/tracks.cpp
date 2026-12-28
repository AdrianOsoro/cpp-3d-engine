#include "life/tracks.hpp"

#include <algorithm>
#include <cmath>

#include "life/network.hpp"

namespace {

constexpr double kBeside = 2.75, kOnABend = 3.5;  // closer than this, a tram and a vehicle touch
constexpr double kOneAboveTheOther = 3.6;
constexpr double kSameWay = 0.5;                  // cosine
constexpr double kGapInAStretch = 6;              // between two touching places, that still make one stretch
constexpr double kGentle = 8;                     // degrees

struct Box {
    double x0 = 1e9, z0 = 1e9, x1 = -1e9, z1 = -1e9;
};
Box box_of(const Path& path) {
    Box b;
    for (const Spot& p : path.points) {
        b = {std::min(b.x0, p.x), std::min(b.z0, p.z), std::max(b.x1, p.x), std::max(b.z1, p.z)};
    }
    return b;
}
bool apart(const Box& a, const Box& b) { return a.x0 > b.x1 + kOnABend || b.x0 > a.x1 + kOnABend || a.z0 > b.z1 + kOnABend || b.z0 > a.z1 + kOnABend; }

template <class T>
const std::vector<T>& find_in(const std::map<int, std::vector<T>>& all, int id) {
    static const std::vector<T> none;
    const auto found = all.find(id);
    return found == all.end() ? none : found->second;
}

}  // namespace

const std::vector<TrackCrossing>& Tracks::crossings(int track) const { return find_in(crossings_, track); }
const std::vector<SharedStretch>& Tracks::shared(int lane) const { return find_in(shared_, lane); }
const std::vector<std::pair<double, double>>& Tracks::cuts(int lane) const { return find_in(cuts_, lane); }

void Tracks::add(const std::vector<Lane>& lanes, const std::vector<Junction>& junctions, std::size_t first) {
    std::vector<Box> boxes;
    std::vector<int> tracks, others;
    for (std::size_t i = 0; i < lanes.size(); ++i) {
        boxes.push_back(box_of(lanes[i].path));
        (lanes[i].way == Way::tram ? tracks : others).push_back(static_cast<int>(i));
    }
    for (const int t : tracks) {
        for (const int o : others) {
            const auto a = static_cast<std::size_t>(t), b = static_cast<std::size_t>(o);
            if (std::max(a, b) >= first && !apart(boxes[a], boxes[b])) {
                compare(lanes, junctions, t, o);
            }
        }
        std::ranges::sort(crossings_[t], {}, &TrackCrossing::from);
    }
}

void Tracks::compare(const std::vector<Lane>& lanes, const std::vector<Junction>& junctions, int track, int other) {
    const Lane &t = lanes[static_cast<std::size_t>(track)], &o = lanes[static_cast<std::size_t>(other)];
    const double near = o.is_turn() && o.bend > kGentle ? kOnABend : kBeside;
    struct Run {
        double t0, t1, o0, o1;
        bool same_way = true;
        double shift = 0;  // where they first touch
    };
    std::vector<Run> runs;
    for (std::size_t i = 0; i < t.path.points.size(); ++i) {
        const Spot& p = t.path.points[i];
        double least = near;
        std::size_t at = 0;
        double low = 1e9, high = -1e9;
        for (std::size_t k = 0; k < o.path.points.size(); ++k) {
            const Spot& q = o.path.points[k];
            const double away = std::hypot(p.x - q.x, p.z - q.z);
            if (away >= near || std::abs(p.y - q.y) > kOneAboveTheOther) {
                continue;
            }
            low = std::min(low, o.path.travelled[k]);
            high = std::max(high, o.path.travelled[k]);
            if (away < least) {
                least = away;
                at = k;
            }
        }
        if (high < low) {
            continue;
        }
        const double s = t.path.travelled[i], along = o.path.travelled[at];
        const Pose here = t.path.at(s), there = o.path.at(along);
        const bool same = here.along_x * there.along_x + here.along_z * there.along_z > kSameWay;
        if (runs.empty() || s - runs.back().t1 > kGapInAStretch) {
            // Seen from the lane, right beside it: the lane may begin a little further on than the nearest place on the track.
            const double further = (p.x - there.at.x) * there.along_x + (p.z - there.at.z) * there.along_z;
            runs.push_back({s, s, low, high, same, along + further - s});
        } else {
            Run& run = runs.back();
            run = {run.t0, s, std::min(run.o0, low), std::max(run.o1, high), run.same_way && same, run.shift};
        }
    }
    if (runs.empty()) {
        return;
    }
    // Where a road just goes on nobody asks for the way, so there they stay behind each other as on the road itself.
    const bool goes_on = o.is_turn() && junctions[static_cast<std::size_t>(o.junction)].flows && std::ranges::all_of(runs, &Run::same_way);
    if (o.is_turn() && !goes_on) {
        auto& known = crossings_[track];
        auto found = std::ranges::find(known, o.junction, &TrackCrossing::key);
        if (found == known.end()) {
            known.push_back({o.junction, 1e9, -1e9, {}});
            found = known.end() - 1;
        }
        found->from = std::min(found->from, runs.front().t0 - 1);
        found->to = std::max(found->to, runs.back().t1 + 1);
        found->turns.push_back(other);
        return;
    }
    for (const Run& run : runs) {
        if (run.same_way) {
            shared_[track].push_back({other, run.t0 - 1, run.t1 + 1, run.shift});
            shared_[other].push_back({track, run.o0 - 1, run.o1 + 1, -run.shift});
        } else {
            crossings_[track].push_back({-1 - other, run.t0 - 1, run.t1 + 1, {}, run.o0 - 1, run.o1 + 1});
            cuts_[other].emplace_back(run.o0 - 1, run.o1 + 1);
        }
    }
}

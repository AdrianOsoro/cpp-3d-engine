#include "life/real_roads.hpp"

#include <span>
#include <deque>
#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <numeric>
#include <string_view>

#include "life/real_trams.hpp"
#include "real/ground.hpp"
#include "real/lanes.hpp"
#include "real/region.hpp"
#include "real/span.hpp"
#include "real/survey.hpp"

namespace {

constexpr float kShortest = 10;       // a piece of road shorter than this between two junctions makes them one
constexpr float kLongestInside = 40;  // but never one longer than this
constexpr float kHandOver = 12;       // so much of a lane belongs to the region of the junction at its end
constexpr float kTurnRoom = 6;        // before the end of a road that ends
constexpr double kAside = 35, kBack = 150;  // degrees: less is straight on, more is turning back

enum class Side { left, on, right };

struct Break {
    float at = 0;
    int node = 0;
    // On the part of the way before this node, and on the part after it.
    float clear_before = 0, stop_before = 0, clear_after = 0, stop_after = 0;
    real::Wait wait_before = real::Wait::none, wait_after = real::Wait::none;
};
struct Node {
    std::int64_t id = 0;
    real::Metres at{};
    bool junction = false, lights = false;
    int ends = 0;  // ways that begin or end here
    int group = 0;
};
struct Segment {
    std::size_t way = 0;
    int a = 0, b = 0;  // nodes at its start and end
    float s0 = 0, s1 = 0;
    float begin[2]{}, end[2]{};  // of lanes along the way, and of those against it
    float mouth_begin[2]{}, mouth_end[2]{};  // the same before they were kept clear of other roads
    real::Wait wait[2]{};        // at their ends
    bool inside = false;
    // The pieces that end and begin at its junctions, from the kerb inwards; -1: not in this region.
    std::vector<int> arriving[2], leaving[2];
};
struct Hop {
    int segment = 0, direction = 0;
};

constexpr float kPassing = 2.7F;  // between the middles of two lanes, so that vehicles pass each other

// The lanes of a way. In a narrow street people keep close to the kerb when somebody comes the other way.
real::CrossSection lanes_of(const real::Way& way) {
    real::CrossSection section = real::cross_section(way);
    for (std::size_t i = 0; i + 1 < section.lanes.size(); ++i) {
        auto &left = section.lanes[i], &right = section.lanes[i + 1];
        const float missing = kPassing - (right.middle - left.middle);
        if (left.forward != right.forward && missing > 0) {
            left.middle -= missing / 2;
            right.middle += missing / 2;
        }
    }
    return section;
}

// Not a street so narrow that two cars cannot pass.
bool drivable(const real::Way& way) {
    constexpr float kNarrowest = 4.6F;
    return real::sort_of(way) == real::Sort::road && (way.one_way || way.width >= kNarrowest);
}

Pose pose_on(const real::StreetPlan& plan, const real::Way& way, std::size_t w, float s, float side, bool forward) {
    const float half = std::max(way.width, 1.5F) / 2, narrow = plan.half_width(w, s) / half;
    side *= narrow;
    const auto at = plan.place(w, s, side);
    const float length = plan.length(w), near = std::max(0.F, s - 0.5F), far = std::min(length, s + 0.5F);
    const auto p = plan.place(w, near, 0), q = plan.place(w, far, 0);
    const double step = std::max(1e-6, std::hypot(q.x - p.x, q.z - p.z)), sign = forward ? 1 : -1;
    // Blocks go up and down in halves; wheels roll over that.
    double y = 0;
    int counted = 0;
    for (int off = -2; off <= 2; ++off) {
        const float here = s + static_cast<float>(off);
        if (here >= 0 && here <= length) {
            y += plan.surface(w, here, side);
            ++counted;
        }
    }
    y = counted > 0 ? y / counted : plan.surface(w, s, side);
    return {{at.x, y, at.z}, sign * (q.x - p.x) / step, sign * (q.z - p.z) / step};
}

double bend_between(const Pose& in, const Pose& out) {  // degrees, positive to the right
    return std::atan2(in.along_x * out.along_z - in.along_z * out.along_x, in.along_x * out.along_x + in.along_z * out.along_z) * 180 / std::numbers::pi;
}

class Planner {
public:
    Planner(const real::Tile& tile, const World* built) : tile_(tile), built_(built), plan_(tile), region_(tile.region_x, tile.region_z) {}

    RoadPlan run() {
        find_breaks();
        find_segments();
        part_from_others();
        make_pieces();
        make_meetings();
        clear_of_turns();
        leave_out_blocked();
        return std::move(out_);
    }

private:
    int node(std::int64_t id, real::Metres at) {
        const auto [known, is_new] = node_of_.try_emplace(id, static_cast<int>(nodes_.size()));
        if (is_new) {
            nodes_.push_back({id, at, false, false, 0, static_cast<int>(nodes_.size())});
        }
        return known->second;
    }
    int group(int n) const {
        while (nodes_[static_cast<std::size_t>(n)].group != n) {
            n = nodes_[static_cast<std::size_t>(n)].group;
        }
        return n;
    }
    // A group is known by its node with the lowest number on the map, which is the same in every tile.
    void unite(int a, int b) {
        a = group(a);
        b = group(b);
        if (a != b) {
            const bool first = nodes_[static_cast<std::size_t>(a)].id < nodes_[static_cast<std::size_t>(b)].id;
            nodes_[static_cast<std::size_t>(first ? b : a)].group = first ? a : b;
        }
    }
    RegionKey owner(int n) const {
        const auto at = nodes_[static_cast<std::size_t>(group(n))].at;
        return region_of(at.x, at.z);
    }

    void find_breaks();
    void find_segments();
    void part_from_others();
    void make_pieces();
    void make_meetings();
    void make_meeting(int group, const std::vector<int>& segments);
    void settle(Path& path, bool with_ends) const;
    void clear_of_turns();
    bool leave_out_traps(std::vector<bool>& gone) const;
    void leave_out_blocked();
    Path way_across(const Pose& in, const Pose& out, const std::vector<Hop>& hops, Side side, Hop first, int first_lane, Hop last, int last_lane) const;
    Pose along(Path& path, Hop hop, int lane, float from, float to) const;

    const real::Tile& tile_;
    const World* built_;
    real::StreetPlan plan_;
    RegionKey region_;
    std::map<std::int64_t, int> node_of_;
    std::vector<Node> nodes_;
    std::vector<std::vector<Break>> breaks_;  // for each way
    std::vector<Segment> segments_;
    RoadPlan out_;
};

void Planner::find_breaks() {
    breaks_.resize(tile_.ways.size());
    std::map<std::int64_t, std::size_t> way_of;
    for (std::size_t w = 0; w < tile_.ways.size(); ++w) {
        if (drivable(tile_.ways[w]) && plan_.length(w) > 1) {
            way_of.emplace(tile_.ways[w].id, w);
        }
    }
    std::map<int, int> clusters;
    for (const real::JunctionShape& j : plan_.junctions()) {
        const int n = node(j.node, j.at);
        nodes_[static_cast<std::size_t>(n)].junction = true;
        nodes_[static_cast<std::size_t>(n)].lights = j.lights;
        const auto [first, is_new] = clusters.try_emplace(j.cluster, n);
        if (!is_new) {
            unite(n, first->second);
        }
        for (const real::ArmEnd& arm : j.arms) {
            const auto found = way_of.find(arm.way);
            if (found == way_of.end()) {
                continue;
            }
            auto& breaks = breaks_[found->second];
            auto here = std::ranges::find_if(breaks, [&](const Break& b) { return std::abs(b.at - arm.node_at) < 0.01F; });
            if (here == breaks.end()) {
                breaks.push_back({arm.node_at, n, arm.node_at, arm.node_at, arm.node_at, arm.node_at});
                here = breaks.end() - 1;
            }
            const float stop = arm.stop_at < 0 ? arm.clear_at : arm.stop_at;
            if (arm.outward < 0) {
                here->clear_before = arm.clear_at;
                here->stop_before = std::min(stop, arm.clear_at);
                here->wait_before = arm.wait;
            } else {
                here->clear_after = arm.clear_at;
                here->stop_after = std::max(stop, arm.clear_at);
                here->wait_after = arm.wait;
            }
        }
    }
    for (const auto& [id, w] : way_of) {
        const real::Way& way = tile_.ways[w];
        auto& breaks = breaks_[w];
        for (const bool start : {true, false}) {
            const float at = start ? 0 : plan_.length(w);
            const int n = node(start ? way.nodes.front() : way.nodes.back(), start ? way.points.front() : way.points.back());
            ++nodes_[static_cast<std::size_t>(n)].ends;
            if (std::ranges::none_of(breaks, [&](const Break& b) { return std::abs(b.at - at) < 0.01F; })) {
                breaks.push_back({at, n, at, at, at, at});
            }
        }
        std::ranges::sort(breaks, {}, &Break::at);
    }
}

void Planner::find_segments() {
    for (std::size_t w = 0; w < breaks_.size(); ++w) {
        const real::Way& way = tile_.ways[w];
        for (std::size_t i = 0; i + 1 < breaks_[w].size(); ++i) {
            const Break &a = breaks_[w][i], &b = breaks_[w][i + 1];
            Segment s;
            s.way = w;
            s.a = a.node;
            s.b = b.node;
            s.s0 = a.at;
            s.s1 = b.at;
            s.begin[0] = a.clear_after;
            s.end[0] = b.stop_before;
            s.begin[1] = b.clear_before;
            s.end[1] = a.stop_after;
            s.wait[0] = b.wait_before;
            s.wait[1] = a.wait_after;
            const auto ends_here = [&](int n) { return !nodes_[static_cast<std::size_t>(n)].junction && nodes_[static_cast<std::size_t>(n)].ends < 2; };
            if (ends_here(s.b)) {
                s.end[0] = std::max(s.begin[0], s.end[0] - kTurnRoom);
                s.begin[1] = s.end[0];
            }
            if (ends_here(s.a)) {
                s.end[1] = std::min(s.begin[1], s.end[1] + kTurnRoom);
                s.begin[0] = s.end[1];
            }
            // Where one way goes on as another, a short turn joins their lanes.
            constexpr float kJoint = 0.6F;
            const auto joint = [&](int n) { return !nodes_[static_cast<std::size_t>(n)].junction && nodes_[static_cast<std::size_t>(n)].ends >= 2; };
            if (joint(s.a)) {
                s.begin[0] += kJoint;
                s.end[1] += kJoint;
            }
            if (joint(s.b)) {
                s.end[0] -= kJoint;
                s.begin[1] -= kJoint;
            }
            const float length = s.s1 - s.s0, use = std::min(s.end[0] - s.begin[0], s.begin[1] - s.end[1]);
            const bool same = group(s.a) == group(s.b) && s.a != s.b;
            s.inside = s.a != s.b && length < kLongestInside && (way.roundabout || same || use < kShortest) && !ends_here(s.a) && !ends_here(s.b);
            segments_.push_back(s);
        }
    }
    for (const Segment& s : segments_) {
        if (s.inside) {
            unite(s.a, s.b);
        }
    }
}

// Where two roads part or come together they lie on top of each other for a while. That stretch belongs to the junction,
// so that only one of those who would touch there drives on it at a time.
void Planner::part_from_others() {
    constexpr float kFar = 60;
    struct Place {
        int segment, direction;
        float s;
        Pose pose;
    };
    std::map<std::pair<int, int>, std::vector<Place>> cells;
    constexpr double kCell = 4;
    const auto cell = [&](const Spot& p) { return std::pair{static_cast<int>(std::floor(p.x / kCell)), static_cast<int>(std::floor(p.z / kCell))}; };
    std::vector<Place> places;
    for (std::size_t i = 0; i < segments_.size(); ++i) {
        Segment& seg = segments_[i];
        std::ranges::copy(seg.begin, seg.mouth_begin);
        std::ranges::copy(seg.end, seg.mouth_end);
        if (seg.inside) {
            continue;
        }
        const real::Way& way = tile_.ways[seg.way];
        for (const auto& lane : lanes_of(way).lanes) {
            const int d = lane.forward ? 0 : 1;
            const float low = std::min(seg.begin[d], seg.end[d]), high = std::max(seg.begin[d], seg.end[d]);
            for (float s = low; s <= high; s += 1) {
                places.push_back({static_cast<int>(i), d, s, pose_on(plan_, way, seg.way, s, lane.middle, lane.forward)});
                cells[cell(places.back().pose.at)].push_back(places.back());
            }
        }
    }
    for (const Place& p : places) {
        const auto [cx, cz] = cell(p.pose.at);
        for (int x = cx - 1; x <= cx + 1; ++x) {
            for (int z = cz - 1; z <= cz + 1; ++z) {
                const auto found = cells.find({x, z});
                if (found == cells.end()) {
                    continue;
                }
                for (const Place& q : found->second) {
                    if (q.segment == p.segment || std::hypot(q.pose.at.x - p.pose.at.x, q.pose.at.z - p.pose.at.z) >= kPassing || std::abs(q.pose.at.y - p.pose.at.y) > 3) {
                        continue;
                    }
                    Segment& seg = segments_[static_cast<std::size_t>(p.segment)];
                    const Segment& other = segments_[static_cast<std::size_t>(q.segment)];
                    const float sign = p.direction == 0 ? 1.F : -1.F, from_begin = (p.s - seg.mouth_begin[p.direction]) * sign, to_end = (seg.mouth_end[p.direction] - p.s) * sign;
                    if (std::min(from_begin, to_end) > kFar) {
                        continue;
                    }
                    const bool at_end = to_end < from_begin;
                    if (at_end) {
                        float& end = seg.end[p.direction];
                        end = p.direction == 0 ? std::min(end, p.s - 1) : std::max(end, p.s + 1);
                    } else {
                        float& begin = seg.begin[p.direction];
                        begin = p.direction == 0 ? std::max(begin, p.s + 1) : std::min(begin, p.s - 1);
                    }
                    const int mine = at_end == (p.direction == 0) ? seg.b : seg.a;
                    const int theirs = std::abs(q.s - other.s0) < std::abs(q.s - other.s1) ? other.a : other.b;
                    unite(mine, theirs);
                }
            }
        }
    }
    for (Segment& seg : segments_) {
        const float use = std::min(seg.end[0] - seg.begin[0], seg.begin[1] - seg.end[1]);
        if (!seg.inside && seg.a != seg.b && use < kShortest && seg.s1 - seg.s0 < kLongestInside && (seg.begin[0] != seg.mouth_begin[0] || seg.end[0] != seg.mouth_end[0] || seg.begin[1] != seg.mouth_begin[1] || seg.end[1] != seg.mouth_end[1])) {
            seg.inside = true;
            unite(seg.a, seg.b);
        }
    }
}

void Planner::make_pieces() {
    for (Segment& seg : segments_) {
        if (seg.inside) {
            continue;
        }
        const real::Way& way = tile_.ways[seg.way];
        const real::CrossSection section = lanes_of(way);
        const auto count = static_cast<int>(section.lanes.size());
        const int ahead = static_cast<int>(std::ranges::count(section.lanes, true, &real::TrafficLane::forward));
        // Only near this region is the tile sure to know every junction.
        const auto region_at = [&](float s) {
            const auto at = plan_.place(seg.way, s, 0);
            return region_of(at.x, at.z);
        };
        for (const int direction : {0, 1}) {
            const int lanes = direction == 0 ? ahead : count - ahead;
            seg.arriving[direction].assign(static_cast<std::size_t>(lanes), -1);
            seg.leaving[direction].assign(static_cast<std::size_t>(lanes), -1);
            const float sign = direction == 0 ? 1.F : -1.F, begin = seg.begin[direction], end = seg.end[direction], length = (end - begin) * sign;
            if (lanes == 0 || length < 1) {
                continue;
            }
            const RegionKey first = owner(direction == 0 ? seg.a : seg.b), last = owner(direction == 0 ? seg.b : seg.a);
            const float hand = std::min(kHandOver, length / 2);
            // Whole blocks along the way, so that both regions look at the same places.
            const auto owner_at = [&](float s) {
                const float gone = (s - begin) * sign;
                return gone < hand ? first : gone >= length - hand ? last : region_at(s);
            };
            struct Part {
                float from, to;
                std::optional<int> cut_from, cut_to;
                RegionKey region;
            };
            std::vector<Part> parts{{begin, end, {}, {}, first}};
            for (int s = static_cast<int>(direction == 0 ? std::ceil(begin) : std::floor(begin)); (end - static_cast<float>(s)) * sign > 0; s += direction == 0 ? 1 : -1) {
                const auto here = static_cast<float>(s);
                if (const RegionKey region = owner_at(here); region != parts.back().region && (here - parts.back().from) * sign > 1) {
                    parts.back().to = here - 0.5F * sign;
                    parts.back().cut_to = s;
                    parts.push_back({here + 0.5F * sign, end, s, {}, region});
                }
            }
            for (int k = 0; k < lanes; ++k) {
                const int index = direction == 0 ? k : count - 1 - k;
                const real::TrafficLane& lane = section.lanes[static_cast<std::size_t>(index)];
                for (std::size_t n = 0; n < parts.size(); ++n) {
                    const Part& part = parts[n];
                    if (part.region != region_ || (part.to - part.from) * sign < 0.5F) {
                        continue;
                    }
                    RoadPlan::Piece piece;
                    const float whole = (part.to - part.from) * sign;
                    const int steps = std::max(1, static_cast<int>(std::ceil(whole)));
                    for (int i = 0; i <= steps; ++i) {
                        const float s = part.from + sign * whole * static_cast<float>(i) / static_cast<float>(steps);
                        piece.lane.path.add(pose_on(plan_, way, seg.way, s, lane.middle, direction == 0).at);
                    }
                    piece.lane.end = piece.lane.path.length();
                    piece.lane.real = true;
                    piece.lane.number = lanes - 1 - k;
                    piece.lane.way = real::is_motorway(way) ? Way::freeway : lanes > 1 ? Way::boulevard : Way::street;
                    piece.speed = std::clamp(way.speed / 3.6 * 0.75, 4.0, 18.0);
                    if (part.cut_from) {
                        piece.from = RoadPlan::Seam{way.id, *part.cut_from, index};
                    } else {
                        seg.leaving[direction][static_cast<std::size_t>(k)] = static_cast<int>(out_.pieces.size());
                    }
                    if (part.cut_to) {
                        piece.to = RoadPlan::Seam{way.id, *part.cut_to, index};
                        piece.lane.hands_to = parts[n + 1].region;
                    } else {
                        seg.arriving[direction][static_cast<std::size_t>(k)] = static_cast<int>(out_.pieces.size());
                    }
                    out_.pieces.push_back(std::move(piece));
                }
            }
        }
    }
}

void Planner::make_meetings() {
    for (const real::JunctionShape& j : plan_.junctions()) {
        const int g = group(node_of_.at(j.node));
        const bool lights = std::ranges::any_of(nodes_, [&](const Node& n) { return n.lights && group(static_cast<int>(&n - nodes_.data())) == g; });
        const real::Metres at = nodes_[static_cast<std::size_t>(g)].at;
        for (const real::ArmEnd& arm : j.arms) {
            const auto way = std::ranges::find(tile_.ways, arm.way, &real::Way::id);
            if (way == tile_.ways.end() || !drivable(*way)) {
                continue;
            }
            const auto w = static_cast<std::size_t>(way - tile_.ways.begin());
            const float length = plan_.length(w), s = std::clamp(arm.clear_at, 0.F, length);
            const real::Metres p = plan_.place(w, std::max(0.F, s - 1), 0), q = plan_.place(w, std::min(length, s + 1), 0);
            out_.mouths.push_back({w, arm.clear_at, arm.stop_at, arm.outward, arm.walk, lights, std::abs(q.x - p.x) > std::abs(q.z - p.z), {at.x, 0, at.z}});
        }
    }
    std::map<std::int64_t, std::pair<int, std::vector<int>>> groups;  // by the map's number, so that the order is always the same
    for (std::size_t i = 0; i < segments_.size(); ++i) {
        for (const int n : {segments_[i].a, segments_[i].b}) {
            const int g = group(n);
            auto& [which, segments] = groups[nodes_[static_cast<std::size_t>(g)].id];
            which = g;
            if (segments.empty() || segments.back() != static_cast<int>(i)) {
                segments.push_back(static_cast<int>(i));
            }
        }
    }
    for (const auto& [id, found] : groups) {
        if (owner(found.first) == region_) {
            make_meeting(found.first, found.second);
        }
    }
}

// Adds a stretch of a lane, counted from the kerb; returns where it ends.
Pose Planner::along(Path& path, Hop hop, int lane, float from, float to) const {
    const Segment& seg = segments_[static_cast<std::size_t>(hop.segment)];
    const real::Way& way = tile_.ways[seg.way];
    const auto section = lanes_of(way);
    const bool forward = hop.direction == 0;
    const float side = section.lanes[static_cast<std::size_t>(forward ? lane : static_cast<int>(section.lanes.size()) - 1 - lane)].middle;
    const int steps = std::max(1, static_cast<int>(std::abs(to - from)));
    for (int i = 0; i <= steps; ++i) {
        path.add(pose_on(plan_, way, seg.way, std::lerp(from, to, static_cast<float>(i) / static_cast<float>(steps)), side, forward).at);
    }
    return pose_on(plan_, way, seg.way, to, side, forward);
}

// Follows the streets inside a wide junction, so that nobody cuts across the middle of a roundabout.
Path Planner::way_across(const Pose& in, const Pose& out, const std::vector<Hop>& hops, Side side, Hop first, int first_lane, Hop last, int last_lane) const {
    Path path;
    Pose from = in;
    const Segment &one = segments_[static_cast<std::size_t>(first.segment)], &two = segments_[static_cast<std::size_t>(last.segment)];
    if (one.end[first.direction] != one.mouth_end[first.direction]) {
        from = along(path, first, first_lane, one.end[first.direction], one.mouth_end[first.direction]);
    }
    for (const Hop& hop : hops) {
        const Segment& seg = segments_[static_cast<std::size_t>(hop.segment)];
        const real::Way& way = tile_.ways[seg.way];
        if (seg.s1 - seg.s0 < 8) {
            continue;
        }
        const auto section = lanes_of(way);
        std::vector<float> sides;
        for (const auto& lane : section.lanes) {
            if (lane.forward == (hop.direction == 0)) {
                sides.push_back(lane.middle);
            }
        }
        if (hop.direction == 1) {
            std::ranges::reverse(sides);  // from the kerb inwards
        }
        if (sides.empty()) {
            continue;
        }
        const float middle = side == Side::left ? sides.front() : side == Side::right ? sides.back() : sides[sides.size() / 2];
        const int bows = way.roundabout ? std::max(1, static_cast<int>((seg.s1 - seg.s0) / 8)) : 1;
        for (int i = 0; i < bows; ++i) {
            const float t = (static_cast<float>(i) + 0.5F) / static_cast<float>(bows), s = hop.direction == 0 ? std::lerp(seg.s0, seg.s1, t) : std::lerp(seg.s1, seg.s0, t);
            const Pose via = pose_on(plan_, way, seg.way, s, middle, hop.direction == 0);
            add_curve(path, from, via);
            from = via;
        }
    }
    if (two.begin[last.direction] != two.mouth_begin[last.direction]) {
        Path rest;
        const float start = two.mouth_begin[last.direction];
        along(rest, last, last_lane, start, two.begin[last.direction]);
        add_curve(path, from, rest.at(0));
        for (const Spot& p : rest.points) {
            path.add(p);
        }
    } else {
        add_curve(path, from, out);
    }
    if (path.points.size() < 2) {
        path.add(in.at);
        path.add(out.at);
    }
    return path;
}

void Planner::make_meeting(int g, const std::vector<int>& segments) {
    RoadPlan::Meeting meeting;
    int nodes = 0;
    bool junction = false;
    for (const Node& n : nodes_) {
        if (group(static_cast<int>(&n - nodes_.data())) == g) {
            ++nodes;
            junction = junction || n.junction;
            meeting.signals = meeting.signals || n.lights;
        }
    }
    struct Exit {
        int segment, direction;
        std::vector<Hop> hops;
        Side side;
        double bend;
    };
    const auto of = [&](int i) -> Segment& { return segments_[static_cast<std::size_t>(i)]; };
    const auto path_of = [&](int piece) -> const Path& { return out_.pieces[static_cast<std::size_t>(piece)].lane.path; };
    int exits_in_all = 0, approaches = 0;
    bool merges = false;
    std::map<int, int> into;
    for (const int i : segments) {
        for (const int direction : {0, 1}) {
            Segment& seg = of(i);
            const int arrives_at = direction == 0 ? seg.b : seg.a;
            const auto& lanes = seg.arriving[direction];
            if (seg.inside || group(arrives_at) != g || lanes.empty() || std::ranges::count(lanes, -1) != 0) {
                continue;
            }
            ++approaches;
            const Pose in = path_of(lanes.back()).at(path_of(lanes.back()).length());
            // The shortest way to every node of this junction.
            std::map<int, std::pair<double, std::vector<Hop>>> reached{{arrives_at, {0, {}}}};
            for (bool again = true; again;) {
                again = false;
                for (const int k : segments) {
                    const Segment& s = of(k);
                    if (!s.inside) {
                        continue;
                    }
                    const auto section = lanes_of(tile_.ways[s.way]);
                    for (const int d : {0, 1}) {
                        const int from = d == 0 ? s.a : s.b, to = d == 0 ? s.b : s.a;
                        const auto known = reached.find(from);
                        if (known == reached.end() || std::ranges::none_of(section.lanes, [&](const auto& lane) { return lane.forward == (d == 0); })) {
                            continue;
                        }
                        const double away = known->second.first + s.s1 - s.s0;
                        const auto old = reached.find(to);
                        if (old == reached.end() || away < old->second.first - 1e-6) {
                            auto hops = known->second.second;
                            hops.push_back({k, d});
                            reached[to] = {away, std::move(hops)};
                            again = true;
                        }
                    }
                }
            }
            std::vector<Exit> exits;
            for (const int k : segments) {
                for (const int d : {0, 1}) {
                    const Segment& s = of(k);
                    const auto from = reached.find(d == 0 ? s.a : s.b);
                    if (s.inside || from == reached.end() || s.leaving[d].empty() || std::ranges::count(s.leaving[d], -1) != 0 || (k == i && d != direction)) {
                        continue;
                    }
                    const double bend = bend_between(in, path_of(s.leaving[d].front()).at(0));
                    exits.push_back({k, d, from->second.second, bend < -kAside ? Side::left : bend > kAside ? Side::right : Side::on, bend});
                }
            }
            if (std::ranges::any_of(exits, [](const Exit& e) { return std::abs(e.bend) < kBack; })) {
                std::erase_if(exits, [](const Exit& e) { return std::abs(e.bend) >= kBack; });
            }
            // What the signs forbid, or say is the only way.
            const std::int64_t here = tile_.ways[seg.way].id;
            for (const real::TurnRule& rule : tile_.turn_rules) {
                const auto at = node_of_.find(rule.node);
                if (rule.from_way != here || at == node_of_.end() || group(at->second) != g) {
                    continue;
                }
                const auto takes_it = [&](const Exit& e) {
                    const auto is_it = [&](int s) { return tile_.ways[of(s).way].id == rule.to_way; };
                    return rule.to_way != here && (is_it(e.segment) || std::ranges::any_of(e.hops, [&](const Hop& hop) { return is_it(hop.segment); }));
                };
                if (!rule.only) {
                    std::erase_if(exits, takes_it);
                } else if (std::ranges::any_of(exits, takes_it)) {
                    std::erase_if(exits, [&](const Exit& e) { return !takes_it(e); });
                }
            }
            exits_in_all += static_cast<int>(exits.size());
            const auto n = static_cast<int>(lanes.size());
            const auto section = lanes_of(tile_.ways[seg.way]);
            const auto total = static_cast<int>(section.lanes.size());
            const auto words = [&](int k) -> const std::string& { return section.lanes[static_cast<std::size_t>(direction == 0 ? k : total - 1 - k)].turns; };
            const auto turn = [&](int k, const Exit& e, int onto) {
                const int from = lanes[static_cast<std::size_t>(k)], to = of(e.segment).leaving[e.direction][static_cast<std::size_t>(onto)];
                const Pose start = path_of(from).at(path_of(from).length()), goal = path_of(to).at(0);
                const real::Wait wait = seg.wait[direction];
                const int rank = (wait == real::Wait::stop_sign ? 4 : wait == real::Wait::give_way ? 2 : 0) + (junction && e.side == Side::right ? 1 : 0);
                // The posts at the stop lines show green first to those who drive more along x than along z.
                meeting.turns.push_back({from, to, way_across(start, goal, e.hops, e.side, {i, direction}, k, {e.segment, e.direction}, onto), meeting.signals ? (std::abs(start.along_x) > std::abs(start.along_z) ? 1 : 0) : -1, rank, e.hops.empty()});
                merges = merges || into[to]++ > 0;
            };
            std::vector<int> turns_of(static_cast<std::size_t>(n), 0);
            // The lane beyond that lies most nearly ahead.
            const auto ahead_of = [&](int k, const Exit& e) {
                const Path& path = path_of(lanes[static_cast<std::size_t>(k)]);
                const Pose p = path.at(path.length());
                const auto& beyond = of(e.segment).leaving[e.direction];
                int best = 0;
                double least = 1e9;
                for (std::size_t m = 0; m < beyond.size(); ++m) {
                    const Pose q = path_of(beyond[m]).at(0);
                    const double off = std::abs((q.at.x - p.at.x) * p.along_z - (q.at.z - p.at.z) * p.along_x);
                    if (off < least) {
                        least = off;
                        best = static_cast<int>(m);
                    }
                }
                return best;
            };
            for (const Exit& e : exits) {
                const std::string_view word = e.side == Side::left ? "left" : e.side == Side::right ? "right" : "through";
                std::vector<int> allowed;
                for (int k = 0; k < n; ++k) {
                    if (words(k).contains(word)) {
                        allowed.push_back(k);
                    }
                }
                if (allowed.empty()) {  // the map does not say
                    for (int k = 0; k < n; ++k) {
                        if (e.side == Side::on || k == (e.side == Side::left ? 0 : n - 1)) {
                            allowed.push_back(k);
                        }
                    }
                }
                const auto beyond = static_cast<int>(of(e.segment).leaving[e.direction].size()), many = static_cast<int>(allowed.size());
                for (int rank = 0; rank < many; ++rank) {
                    const int k = allowed[static_cast<std::size_t>(rank)];
                    const int onto = e.side == Side::left ? std::min(rank, beyond - 1) : e.side == Side::right ? std::max(0, beyond - many + rank) : ahead_of(k, e);
                    turn(k, e, onto);
                    ++turns_of[static_cast<std::size_t>(k)];
                }
            }
            for (int k = 0; k < n && !exits.empty(); ++k) {
                if (turns_of[static_cast<std::size_t>(k)] == 0) {
                    const Exit& e = *std::ranges::min_element(exits, {}, [](const Exit& one) { return std::abs(one.bend); });
                    turn(k, e, ahead_of(k, e));
                }
            }
            // A road that ends: only there one turns round.
            const auto& back = seg.leaving[1 - direction];
            if (exits.empty() && !junction && nodes == 1 && back.size() == lanes.size() && std::ranges::count(back, -1) == 0) {
                for (std::size_t k = 0; k < lanes.size(); ++k) {
                    const Path& from = path_of(lanes[k]);
                    meeting.turns.push_back({lanes[k], back[k], half_circle(from.at(from.length()), path_of(back[k]).at(0)), -1, 0});
                }
            }
        }
    }
    meeting.flows = !junction && !merges && exits_in_all == approaches && !meeting.turns.empty();
    if (meeting.turns.empty()) {
        return;
    }
    std::erase_if(meeting.turns, [](const RoadPlan::Turn& t) { return t.path.points.size() < 2; });
    if (meeting.turns.empty()) {
        return;
    }
    const auto& at = nodes_[static_cast<std::size_t>(g)].at;
    meeting.at = {at.x, meeting.turns.front().path.points.front().y, at.z};
    out_.meetings.push_back(std::move(meeting));
}

// Nobody waits, or has just arrived, where the turn of another sweeps over the road.
void Planner::clear_of_turns() {
    constexpr double kSwept = 3.1, kSweptInAMerge = 3.7, kSweptAtAnAngle = 4.2, kSweptInABend = 6.4, kMost = 45, kLeft = 4;
    std::vector<double> begin(out_.pieces.size(), 0), end;
    for (const RoadPlan::Piece& piece : out_.pieces) {
        end.push_back(piece.lane.path.length());
    }
    for (const RoadPlan::Meeting& m : out_.meetings) {
        std::map<int, std::pair<bool, bool>> used;  // whether turns end or start there
        for (const RoadPlan::Turn& t : m.turns) {
            used[t.from].second = used[t.to].first = true;
        }
        for (const auto& [piece, how] : used) {
            const Path& path = out_.pieces[static_cast<std::size_t>(piece)].lane.path;
            const auto swept = [&](double s) {
                const Pose here = path.at(s);
                const Spot p = here.at;
                return std::ranges::any_of(m.turns, [&](const RoadPlan::Turn& t) {
                    if (t.from == piece || t.to == piece) {
                        return false;
                    }
                    for (std::size_t i = 0; i < t.path.points.size(); ++i) {
                        const Spot& q = t.path.points[i];
                        const double away = std::hypot(p.x - q.x, p.z - q.z);
                        if (away >= kSweptInABend || std::abs(p.y - q.y) >= 3) {
                            continue;
                        }
                        // The ends of long vehicles swing out; those that drive side by side need less room.
                        const Pose there = t.path.at(t.path.travelled[i]);
                        const double across = std::abs(here.along_x * there.along_z - here.along_z * there.along_x);
                        // The back of a bus cuts a corner by more than a block.
                        if (away < kSwept || (across > 0.05 && away < kSweptInAMerge) || (across > 0.25 && away < kSweptAtAnAngle) || across > 0.5) {
                            return true;
                        }
                    }
                    // A long vehicle does not lie along the lane under its nose, but along the last blocks of its way: its back
                    // is still on the lane it came by, and its nose comes round on the next one.
                    constexpr double kTail = 8, kNose = 5, kChord = 6;
                    const Path& before = out_.pieces[static_cast<std::size_t>(t.from)].lane.path;
                    const Path& after = out_.pieces[static_cast<std::size_t>(t.to)].lane.path;
                    const double over = t.path.length();
                    const auto on = [&](double at) { return at < 0 ? before.at(before.length() + at).at : at <= over ? t.path.at(at).at : after.at(at - over).at; };
                    for (double at = -kTail; at <= over + std::min(kNose, after.length() - 1); at += 1) {
                        const Spot nose = on(at), back = on(at - kChord);
                        const double base = std::max(0.1, std::hypot(nose.x - back.x, nose.z - back.z));
                        const double across = std::abs(here.along_x * (nose.z - back.z) - here.along_z * (nose.x - back.x)) / base;
                        if (std::abs(p.y - nose.y) < 3 && across > 0.08 && std::hypot(p.x - nose.x, p.z - nose.z) < kSweptInAMerge) {
                            return true;
                        }
                    }
                    return false;
                });
            };
            const double length = path.length(), reach = std::min(kMost, length / 2 - kLeft);
            for (double away = 0; away < reach; away += 1) {
                if (how.second && swept(length - away)) {
                    end[static_cast<std::size_t>(piece)] = length - away - 1;
                }
                if (how.first && swept(away)) {
                    begin[static_cast<std::size_t>(piece)] = away + 1;
                }
            }
        }
    }
    // Where the lanes go on further to one side, vehicles move over gently, not across the road.
    std::vector<const RoadPlan::Turn*> shifts;
    for (const RoadPlan::Meeting& m : out_.meetings) {
        for (const RoadPlan::Turn& t : m.turns) {
            constexpr double kSlope = 3, kLeastShift = 0.8;
            const auto from = static_cast<std::size_t>(t.from), to = static_cast<std::size_t>(t.to);
            const Path &a = out_.pieces[from].lane.path, &b = out_.pieces[to].lane.path;
            const Pose p = a.at(end[from]), q = b.at(begin[to]);
            const double dx = q.at.x - p.at.x, dz = q.at.z - p.at.z, ahead = dx * p.along_x + dz * p.along_z, aside = std::abs(dz * p.along_x - dx * p.along_z);
            const double bend = bend_between(p, q);
            constexpr double kGentle = 15, kRound = 5;
            if (m.flows && t.direct && std::abs(bend) > kGentle && std::abs(bend) < kBack) {
                // Where a road turns a corner, all go round it in a bow that starts before the corner and ends after it.
                const double cross = p.along_x * q.along_z - p.along_z * q.along_x;
                const double before = (dx * q.along_z - dz * q.along_x) / cross, after = (p.along_x * dz - p.along_z * dx) / cross;
                const double needed = kRound * std::tan(std::abs(bend) / 2 * std::numbers::pi / 180);
                end[from] -= std::clamp(needed - before, 0.0, std::max(0.0, end[from] - a.length() / 2 - 0.5));
                begin[to] += std::clamp(needed - after, 0.0, std::max(0.0, b.length() / 2 - 0.5 - begin[to]));
                shifts.push_back(&t);
                continue;
            }
            if (!t.direct || std::abs(bend) > kAside || aside < kLeastShift || ahead > aside * kSlope) {
                continue;
            }
            double missing = aside * kSlope - ahead;
            const double spare_before = std::max(0.0, end[from] - a.length() / 2 - 0.5), spare_after = std::max(0.0, b.length() / 2 - 0.5 - begin[to]);
            const double after = std::min(spare_after, std::max(missing / 2, missing - spare_before));
            begin[to] += after;
            missing -= after;
            end[from] -= std::clamp(missing, 0.0, spare_before);
            shifts.push_back(&t);
        }
    }
    const auto part = [](const Path& path, double from, double to) {
        Path out;
        for (double s = from; s < to; s += 1) {
            out.add(path.at(s).at);
        }
        out.add(path.at(to).at);
        return out;
    };
    for (RoadPlan::Meeting& m : out_.meetings) {
        for (RoadPlan::Turn& t : m.turns) {
            const Path &from = out_.pieces[static_cast<std::size_t>(t.from)].lane.path, &to = out_.pieces[static_cast<std::size_t>(t.to)].lane.path;
            if (std::ranges::contains(shifts, &t)) {
                Path over;
                add_curve(over, from.at(end[static_cast<std::size_t>(t.from)]), to.at(begin[static_cast<std::size_t>(t.to)]));
                if (over.points.size() >= 2) {
                    t.path = std::move(over);
                    continue;
                }
            }
            Path whole = part(from, end[static_cast<std::size_t>(t.from)], from.length());
            for (const Path& more : {t.path, part(to, 0, begin[static_cast<std::size_t>(t.to)])}) {
                for (const Spot& p : more.points) {
                    whole.add(p);
                }
            }
            t.path = std::move(whole);
        }
    }
    for (std::size_t i = 0; i < out_.pieces.size(); ++i) {
        Lane& lane = out_.pieces[i].lane;
        lane.path = part(lane.path, begin[i], end[i]);
        lane.end = lane.path.length();
    }
}

// Puts a path on the road as it was built, rolling evenly over its half steps.
void Planner::settle(Path& path, bool with_ends) const {
    std::vector<double> tops;
    for (const Spot& p : path.points) {
        tops.push_back(surface_near(*built_, p.x, p.y, p.z, 1.3).value_or(p.y));
    }
    const auto n = static_cast<std::ptrdiff_t>(tops.size());
    for (std::ptrdiff_t i = with_ends ? 0 : 1; i < (with_ends ? n : n - 1); ++i) {
        double sum = 0;
        int counted = 0;
        for (std::ptrdiff_t k = std::max<std::ptrdiff_t>(0, i - 1); k <= std::min(n - 1, i + 1); ++k) {
            sum += tops[static_cast<std::size_t>(k)];
            ++counted;
        }
        path.points[static_cast<std::size_t>(i)].y = sum / counted;
    }
}

// Where a few streets lead only to each other, whoever drives in would turn round and round there until all is full.
bool Planner::leave_out_traps(std::vector<bool>& gone) const {
    constexpr double kWorthwhile = 300;
    std::vector<std::vector<int>> onward(gone.size());
    for (const RoadPlan::Meeting& m : out_.meetings) {
        for (const RoadPlan::Turn& t : m.turns) {
            onward[static_cast<std::size_t>(t.from)].push_back(t.to);
        }
    }
    std::vector<int> traps;
    for (std::size_t i = 0; i < gone.size(); ++i) {
        double reached = 0;
        std::vector<bool> seen(gone.size(), false);
        std::vector<int> open{static_cast<int>(i)};
        seen[i] = true;
        while (!open.empty() && reached < kWorthwhile) {
            const auto here = static_cast<std::size_t>(open.back());
            open.pop_back();
            reached += out_.pieces[here].to ? kWorthwhile : out_.pieces[here].lane.path.length();
            for (const int next : onward[here]) {
                if (!seen[static_cast<std::size_t>(next)]) {
                    seen[static_cast<std::size_t>(next)] = true;
                    open.push_back(next);
                }
            }
        }
        if (!gone[i] && reached < kWorthwhile) {
            traps.push_back(static_cast<int>(i));
        }
    }
    for (const int i : traps) {
        gone[static_cast<std::size_t>(i)] = true;
    }
    return !traps.empty();
}

void Planner::leave_out_blocked() {
    const auto is_blocked = [&](const Path& path) {
        const auto at = first_block(*built_, path, 0, path.length(), 0.85);
        if (at) {
            out_.blocked.push_back(*at);
        }
        return at.has_value();
    };
    std::vector<bool> gone(out_.pieces.size(), false);
    if (built_ != nullptr) {
        for (RoadPlan::Piece& piece : out_.pieces) {
            settle(piece.lane.path, true);
        }
        for (RoadPlan::Meeting& m : out_.meetings) {
            for (RoadPlan::Turn& t : m.turns) {
                // It starts and ends as high as the lanes that it joins.
                t.path.points.front().y = out_.pieces[static_cast<std::size_t>(t.from)].lane.path.points.back().y;
                t.path.points.back().y = out_.pieces[static_cast<std::size_t>(t.to)].lane.path.points.front().y;
                settle(t.path, false);
            }
        }
        for (std::size_t i = 0; i < gone.size(); ++i) {
            const Path& path = out_.pieces[i].lane.path;
            gone[i] = is_blocked(path);
        }
    }
    for (RoadPlan::Meeting& m : out_.meetings) {
        out_.left_out += static_cast<int>(std::erase_if(m.turns, [&](const RoadPlan::Turn& t) { return built_ != nullptr && is_blocked(t.path); }));
    }
    // Nor does anyone take a lane from which there is no way on.
    for (bool again = true; again;) {
        again = false;
        std::vector<bool> leads_on(gone.size(), false);
        for (RoadPlan::Meeting& m : out_.meetings) {
            std::erase_if(m.turns, [&](const RoadPlan::Turn& t) { return gone[static_cast<std::size_t>(t.from)] || gone[static_cast<std::size_t>(t.to)]; });
            for (const RoadPlan::Turn& t : m.turns) {
                leads_on[static_cast<std::size_t>(t.from)] = true;
            }
        }
        for (std::size_t i = 0; i < gone.size(); ++i) {
            if (!gone[i] && !leads_on[i] && !out_.pieces[i].to) {
                gone[i] = again = true;
            }
        }
        again = again || leave_out_traps(gone);
    }
    std::vector<int> number(gone.size(), -1);
    std::vector<RoadPlan::Piece> kept;
    for (std::size_t i = 0; i < gone.size(); ++i) {
        if (!gone[i]) {
            number[i] = static_cast<int>(kept.size());
            kept.push_back(std::move(out_.pieces[i]));
        }
    }
    out_.left_out += static_cast<int>(out_.pieces.size() - kept.size());
    out_.pieces = std::move(kept);
    for (RoadPlan::Meeting& m : out_.meetings) {
        for (RoadPlan::Turn& t : m.turns) {
            t.from = number[static_cast<std::size_t>(t.from)];
            t.to = number[static_cast<std::size_t>(t.to)];
        }
    }
    std::erase_if(out_.meetings, [](const RoadPlan::Meeting& m) { return m.turns.empty(); });
}

}  // namespace

std::optional<double> surface_near(const World& built, double x, double y, double z, double reach, int tall) {
    const int bx = static_cast<int>(std::floor(x)), bz = static_cast<int>(std::floor(z)), low = static_cast<int>(std::floor(y - reach)) - 1, high = static_cast<int>(std::ceil(y + reach));
    std::optional<double> best;
    for (int k = low; k <= high; ++k) {
        if (!built.inside(bx, k, bz) || !built.inside(bx, k + tall, bz)) {
            continue;
        }
        const BlockId block = built.get(bx, k, bz);
        const std::string& state = built.state(block);
        if (block == air || state.starts_with("minecraft:water")) {
            continue;
        }
        bool open = true;
        for (int h = 1; h <= tall; ++h) {
            open = open && built.get(bx, k + h, bz) == air;
        }
        const double top = k + (state.contains("_slab[type=bottom") ? 0.5 : 1.0);
        if (open && std::abs(top - y) <= reach && (!best || std::abs(top - y) < std::abs(*best - y))) {
            best = top;
        }
    }
    return best;
}

std::optional<Spot> first_block(const World& built, const Path& path, double from, double to, double half) {
    constexpr double kFine = 0.25;  // so that no corner of a block is missed between two looks
    for (int i = 0; from + (i - 1) * kFine < to || i == 0; ++i) {
        const Pose p = path.at(std::min(to, from + i * kFine));
        for (const double side : {0.0, -half, half}) {
            const double x = p.at.x - p.along_z * side, z = p.at.z + p.along_x * side;
            if (region_of(x, z) != region_of(built.x0(), built.z0())) {
                continue;
            }
            // Beside the middle a wheel may roll over a kerb.
            if (!surface_near(built, x, p.at.y, z, side == 0.0 ? 0.8 : 1.2)) {
                return p.at;
            }
        }
    }
    return std::nullopt;
}

RoadPlan plan_roads(const real::Tile& tile, const World* built) {
    RoadPlan plan = Planner(tile, built).run();
    add_tracks(plan, tile, built);
    return plan;
}

bool RealRoads::has(RegionKey region) const { return real::has_tile(tiles_, region.first, region.second); }

namespace {

// Where people walk over the tracks of trams, for both: along the tracks and along the ways.
void find_walked_tracks(RoadPlan& plan) {
    constexpr double kBeside = 1.8;  // half a tram and half a person, and a little more
    constexpr double kStep = 0.5, kCell = 4, kTogether = 3, kUnder = 2.5;
    struct Place {
        Spot at;
        std::vector<double>* walked;
        double along;
    };
    std::map<std::pair<int, int>, std::vector<Place>> places;
    const auto cell = [](double v) { return static_cast<int>(std::floor(v / kCell)); };
    std::deque<std::pair<std::vector<double>, std::vector<std::pair<double, double>>*>> tracks;
    // Where the next region takes a track over, it goes on straight for a while: a way beside the border runs near it, too.
    constexpr double kBeyond = 4;
    const auto add = [&](const Path& path, std::vector<std::pair<double, double>>& walked, bool comes_from_there, bool goes_on_there) {
        std::vector<double>& found = tracks.emplace_back(std::vector<double>{}, &walked).first;
        const double length = path.length();
        for (double s = comes_from_there ? -kBeyond : 0; s <= length + (goes_on_there ? kBeyond : 0); s += kStep) {
            const double on = std::clamp(s, 0.0, length);
            Pose p = path.at(on);
            p.at.x += p.along_x * (s - on);
            p.at.z += p.along_z * (s - on);
            places[{cell(p.at.x), cell(p.at.z)}].push_back({p.at, &found, on});
        }
    };
    for (RoadPlan::Piece& piece : plan.pieces) {
        if (piece.lane.way == Way::tram && !piece.lane.closed) {
            add(piece.lane.path, piece.lane.walked, piece.from.has_value(), piece.to.has_value());
        }
    }
    for (RoadPlan::Meeting& m : plan.meetings) {
        for (RoadPlan::Turn& t : m.turns) {
            if (plan.pieces[static_cast<std::size_t>(t.from)].lane.way == Way::tram) {
                add(t.path, t.walked, false, false);
            }
        }
    }
    const auto join = [](std::vector<double>& found, std::vector<std::pair<double, double>>& out) {
        std::ranges::sort(found);
        for (const double s : found) {
            if (out.empty() || s > out.back().second + kTogether) {
                out.emplace_back(s, s);
            }
            out.back().second = s;
        }
    };
    for (WalkPlan::Piece& way : plan.walks.pieces) {
        std::vector<double> over;
        for (double s = 0; s <= way.path.length(); s += kStep) {
            const Spot at = way.path.at(s).at;
            for (int x = cell(at.x) - 1; x <= cell(at.x) + 1; ++x) {
                for (int z = cell(at.z) - 1; z <= cell(at.z) + 1; ++z) {
                    const auto near = places.find({x, z});
                    for (const Place& p : near == places.end() ? std::span<const Place>{} : std::span<const Place>(near->second)) {
                        if (std::hypot(p.at.x - at.x, p.at.z - at.z) < kBeside && std::abs(p.at.y - at.y) < kUnder) {
                            p.walked->push_back(p.along);
                            over.push_back(s);
                        }
                    }
                }
            }
        }
        join(over, way.over_tracks);
        // Who waits before the track stands a little farther off. And a way that begins or ends on a track has nothing before it.
        constexpr double kOff = 0.6;
        const double length = way.path.length();
        for (auto& [from, to] : way.over_tracks) {
            from = from <= kStep ? -1 : from - kOff;
            to = to >= length - kStep ? length + 1 : to + kOff;
        }
    }
    for (auto& [found, walked] : tracks) {
        join(found, *walked);
    }
}

}  // namespace

RoadPlan RealRoads::plan(RegionKey region) const {
    const real::Tile tile = real::load_tile(tiles_, region.first, region.second);
    const real::Span span = real::span_of(tile);
    World world(tile.region_x, tile.region_z, span.bottom, span.top);
    real::build_real_region(world, tile);
    RoadPlan plan = plan_roads(tile, &world);
    const real::Survey survey = real::survey(tile);
    const real::Ground ground = real::shape_ground(survey);
    plan.walks = plan_walks(tile, real::StreetPlan(tile), ground, world, plan.mouths);
    find_walked_tracks(plan);
    plan.work = plan_work(tile, ground, world, plan.walks);
    return plan;
}

RailPlan RealRoads::rails(RegionKey region) const { return plan_rails(real::load_tile(tiles_, region.first, region.second)); }

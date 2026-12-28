#include "life/real_roads.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <numeric>
#include <string_view>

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
    real::Wait wait[2]{};        // at their ends
    bool inside = false;
    // The pieces that end and begin at its junctions, from the kerb inwards; -1: not in this region.
    std::vector<int> arriving[2], leaving[2];
};
struct Hop {
    int segment = 0, direction = 0;
};

bool drivable(const real::Way& way) { return real::sort_of(way) == real::Sort::road; }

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
        make_pieces();
        make_meetings();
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
    void make_pieces();
    void make_meetings();
    void make_meeting(int group, const std::vector<int>& segments);
    void settle(Path& path, bool with_ends) const;
    void leave_out_blocked();
    Path way_across(const Pose& in, const Pose& out, const std::vector<Hop>& hops, Side side) const;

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

void Planner::make_pieces() {
    for (Segment& seg : segments_) {
        if (seg.inside) {
            continue;
        }
        const real::Way& way = tile_.ways[seg.way];
        const real::CrossSection section = real::cross_section(way);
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
                for (const Part& part : parts) {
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

// Follows the streets inside a wide junction, so that nobody cuts across the middle of a roundabout.
Path Planner::way_across(const Pose& in, const Pose& out, const std::vector<Hop>& hops, Side side) const {
    Path path;
    Pose from = in;
    for (const Hop& hop : hops) {
        const Segment& seg = segments_[static_cast<std::size_t>(hop.segment)];
        const real::Way& way = tile_.ways[seg.way];
        if (seg.s1 - seg.s0 < 8) {
            continue;
        }
        const auto section = real::cross_section(way);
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
    add_curve(path, from, out);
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
                    const auto section = real::cross_section(tile_.ways[s.way]);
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
            exits_in_all += static_cast<int>(exits.size());
            const auto n = static_cast<int>(lanes.size());
            const auto section = real::cross_section(tile_.ways[seg.way]);
            const auto total = static_cast<int>(section.lanes.size());
            const auto words = [&](int k) -> const std::string& { return section.lanes[static_cast<std::size_t>(direction == 0 ? k : total - 1 - k)].turns; };
            const auto turn = [&](int k, const Exit& e, int onto) {
                const int from = lanes[static_cast<std::size_t>(k)], to = of(e.segment).leaving[e.direction][static_cast<std::size_t>(onto)];
                const Pose start = path_of(from).at(path_of(from).length()), goal = path_of(to).at(0);
                const real::Wait wait = seg.wait[direction];
                const int rank = (wait == real::Wait::stop_sign ? 4 : wait == real::Wait::give_way ? 2 : 0) + (junction && e.side == Side::right ? 1 : 0);
                // The posts at the stop lines show green first to those who drive more along x than along z.
                meeting.turns.push_back({from, to, way_across(start, goal, e.hops, e.side), meeting.signals ? (std::abs(start.along_x) > std::abs(start.along_z) ? 1 : 0) : -1, rank});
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

void Planner::leave_out_blocked() {
    const auto is_blocked = [&](const Path& path) {
        const auto at = first_block(*built_, path, 0, path.length());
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

std::optional<double> surface_near(const World& built, double x, double y, double z, double reach) {
    const int bx = static_cast<int>(std::floor(x)), bz = static_cast<int>(std::floor(z)), low = static_cast<int>(std::floor(y - reach)) - 1, high = static_cast<int>(std::ceil(y + reach));
    std::optional<double> best;
    constexpr int kTall = 3;  // blocks that a vehicle needs above the road
    for (int k = low; k <= high; ++k) {
        if (!built.inside(bx, k, bz) || !built.inside(bx, k + kTall, bz)) {
            continue;
        }
        const BlockId block = built.get(bx, k, bz);
        const std::string& state = built.state(block);
        if (block == air || state.starts_with("minecraft:water")) {
            continue;
        }
        bool open = true;
        for (int h = 1; h <= kTall; ++h) {
            open = open && built.get(bx, k + h, bz) == air;
        }
        const double top = k + (state.contains("_slab[type=bottom") ? 0.5 : 1.0);
        if (open && std::abs(top - y) <= reach && (!best || std::abs(top - y) < std::abs(*best - y))) {
            best = top;
        }
    }
    return best;
}

std::optional<Spot> first_block(const World& built, const Path& path, double from, double to) {
    constexpr double kFine = 0.25;  // so that no corner of a block is missed between two looks
    for (int i = 0; from + (i - 1) * kFine < to || i == 0; ++i) {
        const Pose p = path.at(std::min(to, from + i * kFine));
        for (const double side : {0.0, -0.8, 0.8}) {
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

RoadPlan plan_roads(const real::Tile& tile, const World* built) { return Planner(tile, built).run(); }

bool RealRoads::has(RegionKey region) const { return real::has_tile(tiles_, region.first, region.second); }

RoadPlan RealRoads::plan(RegionKey region) const {
    const real::Tile tile = real::load_tile(tiles_, region.first, region.second);
    const real::Span span = real::span_of(tile);
    World world(tile.region_x, tile.region_z, span.bottom, span.top);
    real::build_real_region(world, tile);
    return plan_roads(tile, &world);
}

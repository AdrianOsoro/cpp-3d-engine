#include "life/real_trams.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <set>

#include "real/lanes.hpp"
#include "real/tile.hpp"

namespace {

constexpr float kHandOver = 12;       // so much of a track belongs to the region of the junction at its end, as for roads
constexpr float kShortest = 27;       // a whole tram cannot stand between two switches closer than this: they become one
constexpr float kLongestTrim = 45, kShortestTerminus = 34;
constexpr double kApart = 2.75;       // between the middles of two tracks on which trams pass each other
constexpr double kSharpest = 40;      // degrees at a node; no tram turns there more sharply, it only crosses the other track
constexpr float kJoint = 0.6F;
constexpr double kLongestRoute = 160;
constexpr double kStopReach = 9;      // a stop lies no farther than this from its track
constexpr double kHalfATram = 12;

struct Segment {
    std::size_t way = 0;
    std::int64_t a = 0, b = 0;  // nodes at its start and end
    float s0 = 0, s1 = 0, low = 0, high = 0;  // the part in use lies between low and high
    bool inside = false;
    std::int64_t switch_at = 0;  // of a track that ends: the node where trams come in and go out
    bool is_terminus = false;
    bool used[2]{true, true};  // by direction
    int arriving[2]{-1, -1}, leaving[2]{-1, -1};  // pieces, by direction
};
struct Hop {
    int segment = 0, direction = 0;
};

double bend_between(double ax, double az, double bx, double bz) { return std::abs(std::atan2(ax * bz - az * bx, ax * bx + az * bz)) * 180 / std::numbers::pi; }

// Rounds the corners between the map's points. The ends stay where they are, for others join there.
void smooth(Path& path) {
    const std::vector<Spot> old = path.points;
    const auto n = static_cast<std::ptrdiff_t>(old.size());
    Path out;
    for (std::ptrdiff_t i = 0; i < n; ++i) {
        const std::ptrdiff_t reach = std::min({std::ptrdiff_t{3}, i, n - 1 - i});
        Spot sum{};
        for (std::ptrdiff_t k = i - reach; k <= i + reach; ++k) {
            const Spot& p = old[static_cast<std::size_t>(k)];
            sum = {sum.x + p.x, sum.y + p.y, sum.z + p.z};
        }
        const auto count = static_cast<double>(2 * reach + 1);
        out.add({sum.x / count, sum.y / count, sum.z / count});
    }
    path = std::move(out);
}

class Planner {
public:
    Planner(RoadPlan& out, const real::Tile& tile, const World* built) : out_(out), tile_(tile), built_(built), plan_(tile), region_(tile.region_x, tile.region_z) {}

    void run() {
        first_piece_ = out_.pieces.size();
        first_meeting_ = out_.meetings.size();
        find_segments();
        keep_left();
        trim();
        make_pieces();
        make_switches();
        place_stops();
        leave_out_blocked();
    }

private:
    std::int64_t group(std::int64_t node) const {
        while (group_.at(node) != node) {
            node = group_.at(node);
        }
        return node;
    }
    void unite(std::int64_t a, std::int64_t b) {
        a = group(a);
        b = group(b);
        group_[std::max(a, b)] = std::min(a, b);  // the lowest number, which is the same in every tile
    }
    RegionKey owner(std::int64_t node) const {
        const auto at = at_.at(group(node));
        return region_of(at.x, at.z);
    }
    const real::Way& way_of(const Segment& s) const { return tile_.ways[s.way]; }
    bool runs(const Segment& s, int direction) const { return s.used[direction] && (direction == 0 || !way_of(s).one_way); }
    // The map draws some pairs of tracks closer than two trams are wide. Each gives way by half of what is missing.
    std::pair<double, double> room_beside(const Segment& seg, float s) const {
        constexpr double kEnough = 2.85, kSameTrack = 1.5;
        if (!way_of(seg).one_way) {
            return {0, 0};
        }
        const auto p = plan_.place(seg.way, s, 0);
        const auto [ux, uz] = direction_at(seg.way, s);
        double least = kEnough, x = 0, z = 0;
        for (const Beside& b : tracks_) {
            const double dx = p.x - b.x, dz = p.z - b.z, away = std::abs(dx * uz - dz * ux);
            if (std::hypot(dx, dz) < kEnough + 0.5 && away < least && away > kSameTrack && b.along_x * ux + b.along_z * uz < -0.95) {
                least = away;
                const double side = -dx * uz + dz * ux > 0 ? 1 : -1;  // this one lies to the right of the other, or to the left
                x = -uz * side * (kEnough - away) / 2;
                z = ux * side * (kEnough - away) / 2;
            }
        }
        return {x, z};
    }
    std::pair<double, double> direction_at(std::size_t w, float s) const {
        const auto a = plan_.place(w, std::max(0.F, s - 1), 0), b = plan_.place(w, std::min(plan_.length(w), s + 1), 0);
        const double base = std::max(1e-6, std::hypot(b.x - a.x, b.z - a.z));
        return {(b.x - a.x) / base, (b.z - a.z) / base};
    }
    void add_part(Path& path, const Segment& seg, float from, float to) const {
        const int steps = std::max(1, static_cast<int>(std::ceil(std::abs(to - from))));
        for (int i = 0; i <= steps; ++i) {
            const float s = std::lerp(from, to, static_cast<float>(i) / static_cast<float>(steps));
            const auto at = plan_.place(seg.way, s, 0);
            const auto [aside_x, aside_z] = room_beside(seg, s);
            path.add({at.x + aside_x, plan_.surface(seg.way, s, 0), at.z + aside_z});
        }
    }
    // The way a tram faces where it leaves or reaches the end of a segment.
    std::pair<double, double> facing(const Hop& hop, bool at_its_end) const {
        const Segment& seg = segments_[static_cast<std::size_t>(hop.segment)];
        const bool high = at_its_end == (hop.direction == 0);
        const float s = high ? seg.s1 : seg.s0, inner = high ? std::max(seg.s0, s - 2) : std::min(seg.s1, s + 2);
        const auto p = plan_.place(seg.way, std::min(s, inner), 0), q = plan_.place(seg.way, std::max(s, inner), 0);
        const double sign = hop.direction == 0 ? 1 : -1;
        return {sign * (q.x - p.x), sign * (q.z - p.z)};
    }

    void find_segments();
    void keep_left();
    void trim();
    void make_pieces();
    void make_switches();
    void place_stops();
    void leave_out_blocked();

    RoadPlan& out_;
    const real::Tile& tile_;
    const World* built_;
    real::StreetPlan plan_;
    RegionKey region_;
    std::map<std::int64_t, std::int64_t> group_;
    std::map<std::int64_t, real::Metres> at_;
    std::vector<Segment> segments_;
    struct Beside {
        double x, z, along_x, along_z;
    };
    std::vector<Beside> tracks_;  // all that go one way, a point for each block
    std::set<int> goes_out_;  // pieces on which trams leave a terminus
    std::size_t first_piece_ = 0, first_meeting_ = 0;
};

void Planner::find_segments() {
    std::map<std::int64_t, int> uses;
    for (const real::Way& way : tile_.ways) {
        if (way.kind == real::WayKind::tram) {
            for (const std::int64_t n : way.nodes) {
                ++uses[n];
            }
        }
    }
    for (std::size_t w = 0; w < tile_.ways.size(); ++w) {
        const real::Way& way = tile_.ways[w];
        if (way.kind != real::WayKind::tram || plan_.length(w) < 1) {
            continue;
        }
        for (float s = 0; way.one_way && s <= plan_.length(w); s += 1) {
            const auto p = plan_.place(w, s, 0);
            const auto [x, z] = direction_at(w, s);
            tracks_.push_back({p.x, p.z, x, z});
        }
        double along = 0;
        std::size_t last = 0;
        double last_at = 0;
        for (std::size_t i = 0; i < way.points.size(); ++i) {
            along += i == 0 ? 0 : std::hypot(way.points[i].x - way.points[i - 1].x, way.points[i].z - way.points[i - 1].z);
            if (i > 0 && i + 1 < way.points.size() && uses[way.nodes[i]] < 2) {
                continue;
            }
            const std::int64_t n = way.nodes[i];
            group_.try_emplace(n, n);
            at_.try_emplace(n, way.points[i]);
            if (i > 0 && along - last_at > 0.05) {
                Segment s;
                s.way = w;
                s.a = way.nodes[last];
                s.b = n;
                s.s0 = static_cast<float>(last_at);
                s.s1 = i + 1 == way.points.size() ? plan_.length(w) : static_cast<float>(along);
                segments_.push_back(s);
            }
            last = i;
            last_at = along;
        }
    }
    const auto ends_here = [&](std::int64_t n) {
        return std::ranges::count_if(segments_, [&](const Segment& s) { return s.a == n || s.b == n; }) < 2;
    };
    for (Segment& s : segments_) {
        s.inside = s.a != s.b && s.s1 - s.s0 < kShortest && !ends_here(s.a) && !ends_here(s.b);
    }
    for (Segment& s : segments_) {
        // A track for both directions that ends, long enough for a tram to turn back there.
        if (!way_of(s).one_way && ends_here(s.a) != ends_here(s.b) && s.s1 - s.s0 > kShortestTerminus) {
            s.is_terminus = true;
            s.switch_at = ends_here(s.a) ? s.b : s.a;
        }
        if (s.inside) {
            unite(s.a, s.b);
        }
    }
}

// Where the map does not say in which direction trams use a long track, two could meet on it. The track beside it tells:
// trams keep left like everyone. A siding between two tracks stays empty.
void Planner::keep_left() {
    constexpr double kNextTrack = 6, kSameTrack = 1.5;
    for (Segment& seg : segments_) {
        if (seg.inside || seg.is_terminus || way_of(seg).one_way) {
            continue;
        }
        const float middle = (seg.s0 + seg.s1) / 2;
        const auto p = plan_.place(seg.way, middle, 0), q = plan_.place(seg.way, middle + 0.5F, 0);
        bool on_left = false, on_right = false;
        for (const Segment& other : segments_) {
            for (float s = other.s0; &other != &seg && s <= other.s1; s += 1) {
                const auto at = plan_.place(other.way, s, 0);
                const double away = std::hypot(at.x - p.x, at.z - p.z);
                if (away > kSameTrack && away < kNextTrack) {
                    const double right = -(at.x - p.x) * (q.z - p.z) + (at.z - p.z) * (q.x - p.x);
                    (right > 0 ? on_right : on_left) = true;
                }
            }
        }
        seg.used[0] = !on_left;
        seg.used[1] = on_left && !on_right;
    }
}

// Beside a switch the two tracks still lie on each other; there one tram goes after the other.
void Planner::trim() {
    std::map<std::int64_t, std::vector<std::size_t>> round;
    for (std::size_t i = 0; i < segments_.size(); ++i) {
        Segment& s = segments_[i];
        s.low = s.s0;
        s.high = s.s1;
        round[group(s.a)].push_back(i);
        if (group(s.b) != group(s.a)) {
            round[group(s.b)].push_back(i);
        }
    }
    const auto too_near = [&](std::size_t self, std::int64_t g, float s) {
        const auto p = plan_.place(segments_[self].way, s, 0);
        for (const std::size_t i : round.at(g)) {
            const Segment& other = segments_[i];
            if (i == self) {
                continue;
            }
            for (float t = other.s0; t <= other.s1; t += 1) {
                const auto q = plan_.place(other.way, t, 0);
                const double away = std::hypot(q.x - p.x, q.z - p.z);
                if (away < kApart) {
                    return true;
                }
                t += static_cast<float>(std::max(0.0, away - kApart - 1));
            }
        }
        return false;
    };
    for (std::size_t i = 0; i < segments_.size(); ++i) {
        Segment& seg = segments_[i];
        if (seg.inside) {
            continue;
        }
        const auto joined = [&](std::int64_t g) { return round.at(g).size() > 1; };
        const float half = (seg.s1 - seg.s0) / 2 - 1, most = std::min(kLongestTrim, half);
        if (joined(group(seg.a))) {
            float cut = std::min(kJoint, std::max(0.F, half));
            for (float c = 0; c < most; c += 1) {
                cut = too_near(i, group(seg.a), seg.s0 + c) ? c + 1 : cut;
            }
            seg.low += cut;
        }
        if (joined(group(seg.b))) {
            float cut = std::min(kJoint, std::max(0.F, half));
            for (float c = 0; c < most; c += 1) {
                cut = too_near(i, group(seg.b), seg.s1 - c) ? c + 1 : cut;
            }
            seg.high -= cut;
        }
    }
}

void Planner::make_pieces() {
    for (Segment& seg : segments_) {
        if (seg.inside) {
            continue;
        }
        for (const int direction : {0, 1}) {
            const float sign = direction == 0 ? 1.F : -1.F, begin = direction == 0 ? seg.low : seg.high, end = direction == 0 ? seg.high : seg.low, length = seg.high - seg.low;
            if (!runs(seg, direction) || length < 1) {
                continue;
            }
            const RegionKey first = owner(direction == 0 ? seg.a : seg.b), last = owner(direction == 0 ? seg.b : seg.a);
            const float hand = std::min(kHandOver, length / 2);
            const auto owner_at = [&](float s) {
                if (seg.is_terminus) {
                    return owner(seg.switch_at);  // all of it, so that one region knows who is on it
                }
                const float gone = (s - begin) * sign;
                const auto at = plan_.place(seg.way, s, 0);
                return gone < hand ? first : gone >= length - hand ? last : region_of(at.x, at.z);
            };
            struct Part {
                float from, to;
                std::optional<int> cut_from, cut_to;
                RegionKey region;
            };
            std::vector<Part> parts{{begin, end, {}, {}, owner_at(begin)}};
            for (int s = static_cast<int>(direction == 0 ? std::ceil(begin) : std::floor(begin)); (end - static_cast<float>(s)) * sign > 0; s += direction == 0 ? 1 : -1) {
                const auto here = static_cast<float>(s);
                if (const RegionKey region = owner_at(here); region != parts.back().region && (here - parts.back().from) * sign > 1) {
                    parts.back().to = here - 0.5F * sign;
                    parts.back().cut_to = s;
                    parts.push_back({here + 0.5F * sign, end, s, {}, region});
                }
            }
            for (std::size_t n = 0; n < parts.size(); ++n) {
                const Part& part = parts[n];
                if (part.region != region_ || (part.to - part.from) * sign < 0.5F) {
                    continue;
                }
                RoadPlan::Piece piece;
                add_part(piece.lane.path, seg, part.from, part.to);
                smooth(piece.lane.path);
                piece.lane.end = piece.lane.path.length();
                piece.lane.real = true;
                piece.lane.way = Way::tram;
                piece.speed = std::clamp(way_of(seg).speed / 3.6 * 0.7, 4.0, 11.0);
                const int id = static_cast<int>(out_.pieces.size());
                if (part.cut_from) {
                    piece.from = RoadPlan::Seam{way_of(seg).id, *part.cut_from, direction};
                } else {
                    seg.leaving[direction] = id;
                }
                if (part.cut_to) {
                    piece.to = RoadPlan::Seam{way_of(seg).id, *part.cut_to, direction};
                    piece.lane.hands_to = parts[n + 1].region;
                } else {
                    seg.arriving[direction] = id;
                }
                out_.pieces.push_back(std::move(piece));
            }
        }
        if (seg.is_terminus && seg.arriving[0] >= 0 && seg.arriving[1] >= 0) {
            const int in = seg.arriving[seg.switch_at == seg.a ? 0 : 1], out = seg.arriving[seg.switch_at == seg.a ? 1 : 0];
            out_.pieces[static_cast<std::size_t>(in)].lane.turns_back = out;
            goes_out_.insert(out);
        }
    }
}

void Planner::make_switches() {
    std::map<std::int64_t, RoadPlan::Meeting> meetings;
    for (std::size_t i = 0; i < segments_.size(); ++i) {
        for (const int direction : {0, 1}) {
            const Segment& start = segments_[i];
            const std::int64_t reached = direction == 0 ? start.b : start.a;
            if (start.arriving[direction] < 0 || owner(reached) != region_) {
                continue;
            }
            // Every way on over the tracks inside, never bending sharply.
            struct Route {
                std::vector<Hop> hops;
                std::int64_t node;
                double length;
            };
            std::vector<Route> open{{{{static_cast<int>(i), direction}}, reached, 0}};
            std::set<int> exits;
            while (!open.empty()) {
                const Route route = std::move(open.back());
                open.pop_back();
                const auto [ax, az] = facing(route.hops.back(), true);
                for (std::size_t k = 0; k < segments_.size(); ++k) {
                    const Segment& next = segments_[k];
                    for (const int d : {0, 1}) {
                        if ((d == 0 ? next.a : next.b) != route.node || !runs(next, d) || std::ranges::any_of(route.hops, [&](const Hop& h) { return h.segment == static_cast<int>(k); })) {
                            continue;
                        }
                        const Hop hop{static_cast<int>(k), d};
                        const auto [bx, bz] = facing(hop, false);
                        if (bend_between(ax, az, bx, bz) > kSharpest) {
                            continue;
                        }
                        Route longer = route;
                        longer.hops.push_back(hop);
                        if (next.inside) {
                            longer.node = d == 0 ? next.b : next.a;
                            longer.length += next.s1 - next.s0;
                            if (longer.length < kLongestRoute) {
                                open.push_back(std::move(longer));
                            }
                            continue;
                        }
                        const int onto = next.leaving[d];
                        if (onto < 0 || !exits.insert(onto).second) {
                            continue;
                        }
                        RoadPlan::Turn turn;
                        turn.from = start.arriving[direction];
                        turn.to = onto;
                        for (std::size_t h = 0; h < longer.hops.size(); ++h) {
                            const Segment& on = segments_[static_cast<std::size_t>(longer.hops[h].segment)];
                            const bool forward = longer.hops[h].direction == 0;
                            const float from = h == 0 ? (forward ? on.high : on.low) : forward ? on.s0 : on.s1;
                            const float to = h + 1 == longer.hops.size() ? (forward ? on.low : on.high) : forward ? on.s1 : on.s0;
                            add_part(turn.path, on, from, to);
                        }
                        if (turn.path.points.size() < 2) {
                            continue;
                        }
                        smooth(turn.path);
                        RoadPlan::Meeting& meeting = meetings[group(reached)];
                        const auto at = at_.at(group(reached));
                        meeting.at = {at.x, turn.path.points.front().y, at.z};
                        meeting.turns.push_back(std::move(turn));
                    }
                }
            }
        }
    }
    for (auto& [node, meeting] : meetings) {
        meeting.flows = meeting.turns.size() == 1;
        out_.meetings.push_back(std::move(meeting));
    }
}

// A tram stops with its middle at the stop, or a little earlier where the track ends.
void Planner::place_stops() {
    for (const real::Spot& spot : tile_.spots) {
        if (spot.kind != real::SpotKind::tram_stop) {
            continue;
        }
        double nearest = kStopReach, along = 0;
        Lane* track = nullptr;
        for (std::size_t i = first_piece_; i < out_.pieces.size(); ++i) {
            Lane& lane = out_.pieces[i].lane;
            if (goes_out_.contains(static_cast<int>(i))) {
                continue;
            }
            for (std::size_t k = 0; k < lane.path.points.size(); ++k) {
                const Spot& p = lane.path.points[k];
                // The platform is on the left of the track, unless it lies between the two: then the nearest one is as good.
                const double away = std::hypot(p.x - spot.at.x, p.z - spot.at.z);
                if (away < nearest) {
                    nearest = away;
                    along = lane.path.travelled[k];
                    track = &lane;
                }
            }
        }
        if (track != nullptr) {
            const double stop = std::min(along + kHalfATram, track->path.length() - 0.5);
            if (std::ranges::none_of(track->stops, [&](double other) { return std::abs(other - stop) < 2 * kHalfATram; })) {
                track->stops.push_back(stop);
                std::ranges::sort(track->stops);
            }
        }
    }
    // Where trams turn back they always stop, with all of the tram on that track.
    for (std::size_t i = first_piece_; i < out_.pieces.size(); ++i) {
        Lane& lane = out_.pieces[i].lane;
        if (lane.turns_back >= 0) {
            const double wanted = lane.stops.empty() ? 0 : lane.stops.back();
            lane.stops = {std::min(std::max(wanted, 2 * kHalfATram + 3), lane.path.length() - 0.5)};
        }
    }
}

void Planner::leave_out_blocked() {
    if (built_ == nullptr) {
        return;
    }
    const auto settle = [&](Path& path, bool with_ends) {
        std::vector<double> tops;
        for (const Spot& p : path.points) {
            tops.push_back(surface_near(*built_, p.x, p.y, p.z, 1.3).value_or(p.y));
        }
        for (std::size_t i = with_ends ? 0 : 1; i + (with_ends ? 0 : 1) < tops.size(); ++i) {
            const std::size_t low = i == 0 ? 0 : i - 1, high = std::min(tops.size() - 1, i + 1);
            double sum = 0;
            for (std::size_t k = low; k <= high; ++k) {
                sum += tops[k];
            }
            path.points[i].y = sum / static_cast<double>(high - low + 1);
        }
    };
    constexpr double kHalf = 0.85;
    const auto is_blocked = [&](const Path& path) {
        const auto at = first_block(*built_, path, 0, path.length(), kHalf);
        if (at) {
            out_.blocked.push_back(*at);
        }
        return at.has_value();
    };
    std::set<int> gone;
    for (std::size_t i = first_piece_; i < out_.pieces.size(); ++i) {
        settle(out_.pieces[i].lane.path, true);
        if (is_blocked(out_.pieces[i].lane.path)) {
            gone.insert(static_cast<int>(i));
        }
    }
    for (std::size_t m = first_meeting_; m < out_.meetings.size(); ++m) {
        auto& turns = out_.meetings[m].turns;
        for (RoadPlan::Turn& t : turns) {
            t.path.points.front().y = out_.pieces[static_cast<std::size_t>(t.from)].lane.path.points.back().y;
            t.path.points.back().y = out_.pieces[static_cast<std::size_t>(t.to)].lane.path.points.front().y;
            settle(t.path, false);
        }
        out_.left_out += static_cast<int>(std::erase_if(turns, [&](const RoadPlan::Turn& t) { return gone.contains(t.from) || gone.contains(t.to) || is_blocked(t.path); }));
    }
    std::erase_if(out_.meetings, [](const RoadPlan::Meeting& m) { return m.turns.empty(); });
    // The others keep their numbers: a track with something on it stays as a lane on which nobody can be put.
    for (const int i : gone) {
        out_.pieces[static_cast<std::size_t>(i)].lane.closed = true;
        ++out_.left_out;
    }
}

}  // namespace

namespace {

// Trams come every minute or so on the city's spine, where nearly all lines run, and a little less often elsewhere.
void set_how_often(RoadPlan& plan, const real::Tile& tile) {
    constexpr double kOnTheSpine = 220, kElsewhere = 280, kInTheStreet = 14, kEvery = 20;
    std::vector<const real::Way*> spine;
    for (const real::Way& way : tile.ways) {
        if (way.kind != real::WayKind::tram && (way.name == "Swanston Street" || way.name == "St Kilda Road")) {
            spine.push_back(&way);
        }
    }
    const auto beside_it = [&](const Spot& at) {
        return std::ranges::any_of(spine, [&](const real::Way* way) {
            for (std::size_t i = 1; i < way->points.size(); ++i) {
                const auto &a = way->points[i - 1], &b = way->points[i];
                const double dx = b.x - a.x, dz = b.z - a.z, square = dx * dx + dz * dz;
                const double part = square > 0 ? std::clamp(((at.x - a.x) * dx + (at.z - a.z) * dz) / square, 0.0, 1.0) : 0;
                if (std::hypot(at.x - a.x - dx * part, at.z - a.z - dz * part) < kInTheStreet) {
                    return true;
                }
            }
            return false;
        });
    };
    for (RoadPlan::Piece& piece : plan.pieces) {
        Lane& lane = piece.lane;
        if (lane.way == Way::tram) {
            int there = 0, looks = 0;
            for (double s = 0; s <= lane.path.length(); s += kEvery, ++looks) {
                there += beside_it(lane.path.at(s).at) ? 1 : 0;
            }
            lane.trams_apart = there * 2 > looks ? kOnTheSpine : kElsewhere;
        }
    }
}

}  // namespace

void add_tracks(RoadPlan& plan, const real::Tile& tile, const World* built) {
    Planner(plan, tile, built).run();
    set_how_often(plan, tile);
}

#include "life/rail_net.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <numbers>
#include <queue>
#include <string_view>
#include <tuple>

#include "real/lanes.hpp"
#include "real/tile.hpp"

namespace {

constexpr double kSharpest = 24;         // degrees at a switch; more, and the tracks only cross there
constexpr double kPlatformFrom = 1.2, kPlatformTo = 6;  // from the track's middle to a platform's edge
constexpr double kLeastPlatform = 45;
constexpr double kStationReach = 45;     // from a station's name on the map to its tracks
constexpr double kNumberedReach = 130;   // the same where the tracks themselves carry the platforms' numbers
constexpr double kHalfPlatform = 75;     // where the map draws no platform
constexpr double kBeside = 6.5;          // the other track of a pair
constexpr double kSignalsEvery = 180;    // on plain line, for trains that follow each other
constexpr double kSidelong = 0.9;        // blocks/s^2 in a bend
constexpr double kEaseOff = 0.8;         // brakes before a lower limit
constexpr double kUsed = 350;            // blocks of detour that a track without trains is worth
constexpr int kCell = 8;

// Those tracks of the City Loop and its viaduct that the map gives no direction. The loops of Clifton Hill and Burnley come
// back over the viaduct to Flinders Street, the other two leave over it; below the city each runs the other way.
struct Runs {
    std::string_view name;
    double x, z;       // roughly where to
    bool deep;         // the long tunnels, or else what lies west of Flinders Street
};
constexpr std::array kRuns{
    Runs{"Clifton Hill", 1, 0, false}, Runs{"Clifton Hill Loop", -1, 0, true}, Runs{"Burnley", 1, 0, false}, Runs{"Burnley Loop", -1, 0, true},
    Runs{"Northern", -1, 0, false},    Runs{"Northern Loop", 1, 0, true},      Runs{"Caulfield", -1, 0, false}, Runs{"Caulfield Loop", 1, 0, true},
    Runs{"East Tunnel", 0, 1, true},   Runs{"West Tunnel", 0, -1, true},
};
constexpr double kDeep = 390;                          // tunnels of these names longer than this
constexpr double kViaductFrom = -100, kViaductTo = -1600;

std::pair<int, int> cell_of(double x, double z) { return {static_cast<int>(std::floor(x / kCell)), static_cast<int>(std::floor(z / kCell))}; }

real::Metres nearest_on(const real::Metres& a, const real::Metres& b, double x, double z) {
    const double dx = b.x - a.x, dz = b.z - a.z, base = dx * dx + dz * dz;
    const double t = base > 0 ? std::clamp(((x - a.x) * dx + (z - a.z) * dz) / base, 0.0, 1.0) : 0;
    return {a.x + dx * t, a.z + dz * t};
}

// "FSS Platform 9 road" is platform 9 of Flinders Street Station.
std::string number_in(const std::string& name) {
    constexpr std::string_view kWord = "Platform ";
    const auto at = name.find(kWord);
    if (at == name.npos) {
        return {};
    }
    const auto from = at + kWord.size();
    return name.substr(from, name.find(' ', from) - from);
}

const Spot& point(const RailPlan::Track& track, int i) { return track.points[static_cast<std::size_t>(i)]; }
int last_of(const RailPlan::Track& track) { return static_cast<int>(track.points.size()) - 1; }

// 1 if a place lies on the right of the track as its points run, -1 on the left.
int side_of(const RailPlan::Track& track, int i, double x, double z) {
    const Spot &a = point(track, std::max(0, i - 1)), &b = point(track, std::min(last_of(track), i + 1));
    return (b.x - a.x) * (z - a.z) - (b.z - a.z) * (x - a.x) > 0 ? 1 : -1;
}

class Platforms {
public:
    Platforms(RailPlan& plan, const real::Tile& tile) : plan_(plan), tile_(tile) {}
    void find() {
        for (const RailPlan::Track& track : plan_.tracks) {
            const std::string number = number_in(track.name);
            if (number.empty()) {
                drawn(track);
            }
            near_name(track, number);
        }
    }

private:
    std::string station_near(const Spot& p) const {
        double reach = 350;
        std::string name;
        for (const real::Spot& s : tile_.spots) {
            if (const double away = std::hypot(s.at.x - p.x, s.at.z - p.z); s.kind == real::SpotKind::station && away < reach) {
                reach = away;
                name = s.name;
            }
        }
        return name;
    }
    void add(const RailPlan::Track& track, int from, int to, int side, const std::string& number) {
        const Spot& middle = point(track, (from + to) / 2);
        const bool known = std::ranges::any_of(plan_.platforms, [&](const RailPlan::Platform& p) { return p.track == track.id && p.from < to && p.to > from; });
        // The region where its middle lies speaks for all of it.
        if (!known && region_of(middle.x, middle.z) == RegionKey{tile_.region_x, tile_.region_z}) {
            plan_.platforms.push_back({track.id, from, to, side, station_near(middle), number});
        }
    }
    void drawn(const RailPlan::Track& track) {
        for (const real::Building& b : tile_.buildings) {
            if (b.sort != "platform" || b.name.starts_with("Stop ")) {
                continue;  // those are for trams
            }
            int from = -1, to = -1, right = 0;
            const real::Line& line = b.outline.outer;
            for (int i = 0; i <= last_of(track); ++i) {
                const Spot& p = point(track, i);
                if (std::hypot(line.front().x - p.x, line.front().z - p.z) > 700) {
                    continue;
                }
                double away = 1e9;
                real::Metres nearest{};
                for (std::size_t k = 0; k < line.size(); ++k) {
                    const real::Metres q = nearest_on(line[k], line[(k + 1) % line.size()], p.x, p.z);
                    if (const double d = std::hypot(q.x - p.x, q.z - p.z); d < away) {
                        away = d;
                        nearest = q;
                    }
                }
                if (away > kPlatformFrom && away < kPlatformTo) {
                    from = from < 0 ? i : from;
                    to = i;
                    right += side_of(track, i, nearest.x, nearest.z);
                }
            }
            if (from >= 0 && to - from > kLeastPlatform) {
                add(track, from, to, right > 0 ? 1 : -1, "");
            }
        }
    }
    void near_name(const RailPlan::Track& track, const std::string& number) {
        for (const real::Spot& s : tile_.spots) {
            if (s.kind != real::SpotKind::station || (track.name.starts_with("FSS") && s.name != "Flinders Street")) {
                continue;
            }
            double away = number.empty() ? kStationReach : kNumberedReach;
            int at = -1;
            for (int i = 0; i <= last_of(track); ++i) {
                const Spot& p = point(track, i);
                if (const double d = std::hypot(p.x - s.at.x, p.z - s.at.z); d < away) {
                    away = d;
                    at = i;
                }
            }
            // A track that only begins or ends near a station does not pass its platform.
            if (at > 0 && at < last_of(track)) {
                const int half = static_cast<int>(kHalfPlatform);
                add(track, std::max(0, at - half), std::min(last_of(track), at + half), side_of(track, at, s.at.x, s.at.z), number);
            }
        }
    }

    RailPlan& plan_;
    const real::Tile& tile_;
};

}  // namespace

RailPlan plan_rails(const real::Tile& tile) {
    RailPlan plan;
    const real::StreetPlan streets(tile);
    const RegionKey region{tile.region_x, tile.region_z};
    for (std::size_t w = 0; w < tile.ways.size(); ++w) {
        const real::Way& way = tile.ways[w];
        // Without the heights worked out along whole lines the rails follow every bump of the land: no train can run on that.
        if (way.kind != real::WayKind::train || way.rail_height.empty() || streets.length(w) < 0.5F) {
            continue;
        }
        RailPlan::Track track;
        track.id = way.id;
        track.name = way.name;
        track.one_way = way.one_way;
        track.tunnel = way.tunnel;
        track.speed = std::clamp(way.speed / 3.6, 6.0, 22.0);
        track.length = static_cast<double>(streets.length(w));
        const int pieces = std::max(1, static_cast<int>(std::ceil(track.length)));
        for (int i = 0; i <= pieces; ++i) {
            const auto s = static_cast<float>(track.length * i / pieces);
            const real::Metres at = streets.place(w, s, 0);
            const bool here = region_of(at.x, at.z) == region;
            track.points.push_back({at.x, here ? streets.surface(w, s, 0) : std::nan(""), at.z});
        }
        double along = 0;
        for (std::size_t i = 0; i < way.points.size(); ++i) {
            along += i == 0 ? 0 : std::hypot(way.points[i].x - way.points[i - 1].x, way.points[i].z - way.points[i - 1].z);
            track.nodes.emplace_back(std::clamp(static_cast<int>(std::lround(along / track.length * pieces)), 0, pieces), way.nodes[i]);
        }
        track.nodes.back().first = pieces;
        plan.tracks.push_back(std::move(track));
    }
    Platforms(plan, tile).find();
    return plan;
}

void RailNet::add_region(RegionKey region, const RailPlan& plan) {
    if (!regions_.insert(region).second) {
        return;
    }
    for (const RailPlan::Track& track : plan.tracks) {
        const auto [known, is_new] = index_.try_emplace(track.id, static_cast<int>(tracks_.size()));
        if (is_new) {
            tracks_.push_back(track);
            continue;
        }
        auto& points = tracks_[static_cast<std::size_t>(known->second)].points;
        for (std::size_t i = 0; i < points.size() && i < track.points.size(); ++i) {
            if (!std::isnan(track.points[i].y)) {
                points[i].y = track.points[i].y;
            }
        }
    }
    for (const RailPlan::Platform& p : plan.platforms) {
        platforms_.try_emplace({p.track, p.from}, p);
    }
}

void RailNet::settle(std::vector<std::vector<Leg>>& under_way) {
    cut();
    for (const std::vector<Leg>& legs : under_way) {
        for (const Leg& leg : legs) {
            for (Edge& e : edges_) {
                if (e.track == leg.track && std::min(leg.from, leg.to) < e.to && std::max(leg.from, leg.to) > e.from) {
                    e.heading = leg.to > leg.from ? 1 : -1;
                    e.used = true;
                }
            }
        }
    }
    find_headings();
    uses_.assign(edges_.size(), 0);
    for (std::vector<Leg>& legs : under_way) {
        carry_on(legs);
    }
    find_lines();
}

// The tracks in pieces, from switch to switch.
void RailNet::cut() {
    edges_.clear();
    at_node_.clear();
    cells_.clear();
    std::map<std::int64_t, int> uses;
    for (const RailPlan::Track& track : tracks_) {
        for (const auto& [at, node] : track.nodes) {
            ++uses[node];
        }
    }
    for (std::size_t t = 0; t < tracks_.size(); ++t) {
        const RailPlan::Track& track = tracks_[t];
        // Where it is cut: at the nodes that others share, and where its height is no longer known.
        std::map<int, std::int64_t> cuts;
        for (const auto& [at, node] : track.nodes) {
            if (uses[node] > 1 || at == 0 || at == last_of(track)) {
                cuts.try_emplace(at, node);
            }
        }
        int from = -1;
        std::int64_t a = 0;
        const auto add = [&](int to, std::int64_t b) {
            if (from >= 0 && to > from) {
                Edge edge;
                edge.track = static_cast<int>(t);
                edge.from = from;
                edge.to = to;
                edge.a = a;
                edge.b = b;
                edges_.push_back(edge);
            }
        };
        for (int i = 0; i <= last_of(track); ++i) {
            if (std::isnan(point(track, i).y)) {
                add(i - 1, 0);
                from = -1;
                continue;
            }
            const auto cut = cuts.find(i);
            const std::int64_t node = cut == cuts.end() ? 0 : cut->second;
            if (from < 0 || node != 0) {
                add(i, node);
                from = i;
                a = node;
            }
        }
        add(last_of(track), 0);
    }
    for (std::size_t e = 0; e < edges_.size(); ++e) {
        Edge& edge = edges_[e];
        const RailPlan::Track& track = tracks_[static_cast<std::size_t>(edge.track)];
        for (const std::int64_t node : {edge.a, edge.b}) {
            if (node != 0) {
                at_node_[node].push_back(static_cast<int>(e));
            }
        }
        for (int i = edge.from; i <= edge.to; ++i) {
            cells_[cell_of(point(track, i).x, point(track, i).z)].emplace_back(static_cast<int>(e), i);
        }
        edge.heading = track.one_way ? 1 : 0;
        for (const auto& [key, platform] : platforms_) {
            const int middle = (platform.from + platform.to) / 2;
            if (platform.track == track.id && middle >= edge.from && middle < edge.to) {
                edge.platform = &platform;
            }
        }
    }
}

void RailNet::find_headings() {
    for (Edge& edge : edges_) {
        const RailPlan::Track& track = tracks_[static_cast<std::size_t>(edge.track)];
        const Spot &first = track.points.front(), &last = track.points.back();
        if (edge.heading != 0) {
            continue;
        }
        const bool deep = track.tunnel && track.length > kDeep, viaduct = std::max(first.x, last.x) < kViaductFrom && std::min(first.x, last.x) > kViaductTo;
        for (const Runs& r : kRuns) {
            if (track.name.contains(r.name) && r.deep == deep && (deep || viaduct)) {
                edge.heading = (last.x - first.x) * r.x + (last.z - first.z) * r.z > 0 ? 1 : -1;
            }
        }
        if (edge.heading != 0 || !number_in(track.name).empty()) {
            continue;
        }
        // Of two tracks side by side trains use the left one. Among more than two this says nothing.
        int left = 0, right = 0, looked = 0;
        for (int i = edge.from + 2; i < edge.to - 1; i += 5, ++looked) {
            const Spot &p = point(track, i), &q = point(track, i + 1);
            const double ux = q.x - p.x, uz = q.z - p.z, base = std::max(1e-6, std::hypot(ux, uz));
            bool on_left = false, on_right = false;
            const auto [cx, cz] = cell_of(p.x, p.z);
            for (int dx = -1; dx <= 1; ++dx) {
                for (int dz = -1; dz <= 1; ++dz) {
                    const auto cell = cells_.find({cx + dx, cz + dz});
                    if (cell == cells_.end()) {
                        continue;
                    }
                    for (const auto& [other, k] : cell->second) {
                        const int its = edges_[static_cast<std::size_t>(other)].track;
                        const Spot& o = point(tracks_[static_cast<std::size_t>(its)], k);
                        const double ahead = ((o.x - p.x) * ux + (o.z - p.z) * uz) / base, side = ((o.z - p.z) * ux - (o.x - p.x) * uz) / base;
                        if (its != edge.track && std::abs(ahead) < 1 && std::abs(side) > 2.5 && std::abs(side) < kBeside && std::abs(o.y - p.y) < 3) {
                            (side > 0 ? on_right : on_left) = true;
                        }
                    }
                }
            }
            left += on_left && !on_right ? 1 : 0;
            right += on_right && !on_left ? 1 : 0;
        }
        if (looked > 4 && std::max(left, right) * 3 > looked * 2) {
            edge.heading = right > left ? 1 : -1;
        }
    }
}

std::pair<double, double> RailNet::facing(Hop hop, bool at_its_end) const {
    const Edge& e = edges_[static_cast<std::size_t>(hop / 2)];
    const RailPlan::Track& track = tracks_[static_cast<std::size_t>(e.track)];
    const bool forward = hop % 2 == 0, high = at_its_end == forward;
    constexpr int kLook = 6;
    const Spot &p = point(track, high ? std::max(e.from, e.to - kLook) : e.from), &q = point(track, high ? e.to : std::min(e.to, e.from + kLook));
    const double sign = forward ? 1 : -1;
    return {sign * (q.x - p.x), sign * (q.z - p.z)};
}

bool RailNet::allowed(Hop hop) const {
    const int heading = edges_[static_cast<std::size_t>(hop / 2)].heading;
    return heading == 0 || (heading > 0) == (hop % 2 == 0);
}

bool RailNet::opens(Hop hop, bool at_its_end) const {
    const Edge& e = edges_[static_cast<std::size_t>(hop / 2)];
    const RailPlan::Track& track = tracks_[static_cast<std::size_t>(e.track)];
    const bool high = at_its_end == (hop % 2 == 0);
    const int beyond = high ? e.to + 1 : e.from - 1;
    return beyond >= 0 && beyond <= last_of(track) && std::isnan(point(track, beyond).y);
}

std::vector<RailNet::Hop> RailNet::next(Hop hop) const {
    std::vector<Hop> out;
    const Edge& e = edges_[static_cast<std::size_t>(hop / 2)];
    const std::int64_t node = hop % 2 == 0 ? e.b : e.a;
    const auto round = at_node_.find(node);
    if (node == 0 || round == at_node_.end()) {
        return out;
    }
    const auto [ax, az] = facing(hop, true);
    for (const int k : round->second) {
        for (const int d : {0, 1}) {
            const Hop onto = 2 * k + d;
            const Edge& n = edges_[static_cast<std::size_t>(k)];
            if (k == hop / 2 || (d == 0 ? n.a : n.b) != node || !allowed(onto)) {
                continue;
            }
            const auto [bx, bz] = facing(onto, false);
            if (std::abs(std::atan2(ax * bz - az * bx, ax * bx + az * bz)) * 180 / std::numbers::pi < kSharpest) {
                out.push_back(onto);
            }
        }
    }
    return out;
}

std::vector<RailNet::Hop> RailNet::before(Hop hop) const {
    std::vector<Hop> out;
    const Edge& e = edges_[static_cast<std::size_t>(hop / 2)];
    const std::int64_t node = hop % 2 == 0 ? e.a : e.b;
    const auto round = at_node_.find(node);
    if (node == 0 || round == at_node_.end()) {
        return out;
    }
    for (const int k : round->second) {
        for (const int d : {0, 1}) {
            const Hop from = 2 * k + d;
            const Edge& n = edges_[static_cast<std::size_t>(k)];
            if (k != hop / 2 && (d == 0 ? n.b : n.a) == node && allowed(from) && std::ranges::contains(next(from), hop)) {
                out.push_back(from);
            }
        }
    }
    return out;
}

// Tracks that others use already cost more, so that all of them see trains.
std::vector<RailNet::Hop> RailNet::cheapest(Hop start, bool forward) const {
    std::map<Hop, std::pair<double, Hop>> best{{start, {0, -1}}};
    using Item = std::pair<double, Hop>;
    std::priority_queue<Item, std::vector<Item>, std::greater<>> open;
    open.emplace(0, start);
    std::set<Hop> done;
    while (!open.empty()) {
        const auto [cost, hop] = open.top();
        open.pop();
        if (!done.insert(hop).second) {
            continue;
        }
        if (opens(hop, forward)) {
            std::vector<Hop> out;
            for (Hop h = hop; h != -1; h = best[h].second) {
                out.push_back(h);
            }
            if (forward) {
                std::ranges::reverse(out);
            }
            return out;
        }
        for (const Hop n : forward ? next(hop) : before(hop)) {
            const Edge& e = edges_[static_cast<std::size_t>(n / 2)];
            const double more = cost + (e.to - e.from) + kUsed * uses_[static_cast<std::size_t>(n / 2)] * (opens(n, forward) ? 2 : 0.1);
            const auto known = best.find(n);
            if (!done.contains(n) && (known == best.end() || more < known->second.first)) {
                best[n] = {more, hop};
                open.emplace(more, n);
            }
        }
    }
    return {};
}

void RailNet::use(const std::vector<Hop>& hops) {
    for (const Hop hop : hops) {
        Edge& e = edges_[static_cast<std::size_t>(hop / 2)];
        e.heading = hop % 2 == 0 ? 1 : -1;
        e.used = true;
        ++uses_[static_cast<std::size_t>(hop / 2)];
    }
}

std::vector<Leg> RailNet::legs_of(const std::vector<Hop>& hops) const {
    std::vector<Leg> legs;
    for (const Hop hop : hops) {
        const Edge& e = edges_[static_cast<std::size_t>(hop / 2)];
        const Leg leg{e.track, hop % 2 == 0 ? e.from : e.to, hop % 2 == 0 ? e.to : e.from};
        if (!legs.empty() && legs.back().track == leg.track && legs.back().to == leg.from) {
            legs.back().to = leg.to;
        } else {
            legs.push_back(leg);
        }
    }
    return legs;
}

// First a way through every platform, then through what is left.
void RailNet::find_lines() {
    lines_.clear();
    std::vector<int> order;
    for (std::size_t e = 0; e < edges_.size(); ++e) {
        order.push_back(static_cast<int>(e));
    }
    std::ranges::sort(order, {}, [&](int e) {
        const Edge& edge = edges_[static_cast<std::size_t>(e)];
        return std::tuple(edge.platform == nullptr, edge.heading == 0, tracks_[static_cast<std::size_t>(edge.track)].id, edge.from);
    });
    for (const int e : order) {
        const Edge& edge = edges_[static_cast<std::size_t>(e)];
        if (uses_[static_cast<std::size_t>(e)] > 0 || (edge.platform == nullptr && !opens(2 * e, true) && !opens(2 * e, false))) {
            continue;
        }
        std::vector<Hop> best;
        double least = 1e18;
        for (const int d : {0, 1}) {
            if (!allowed(2 * e + d)) {
                continue;
            }
            const std::vector<Hop> on = cheapest(2 * e + d, true);
            std::vector<Hop> whole = cheapest(2 * e + d, false);
            if (on.empty() || whole.empty()) {
                continue;
            }
            whole.insert(whole.end(), on.begin() + 1, on.end());
            double cost = 0;
            std::set<int> seen;
            bool twice = false;
            for (const Hop h : whole) {
                const Edge& x = edges_[static_cast<std::size_t>(h / 2)];
                cost += x.to - x.from + kUsed * uses_[static_cast<std::size_t>(h / 2)];
                twice = twice || !seen.insert(h / 2).second;
            }
            if (!twice && cost < least) {
                least = cost;
                best = std::move(whole);
            }
        }
        if (!best.empty()) {
            use(best);
            lines_.push_back(legs_of(best));
        }
    }
}

void RailNet::carry_on(std::vector<Leg>& legs) {
    Leg& last = legs.back();
    const bool forward = last.to > last.from;
    for (std::size_t e = 0; e < edges_.size(); ++e) {
        const Edge& edge = edges_[e];
        if (edge.track != last.track || !(forward ? edge.from <= last.to && last.to < edge.to : edge.from < last.to && last.to <= edge.to)) {
            continue;
        }
        const std::vector<Hop> hops = cheapest(static_cast<Hop>(2 * e) + (forward ? 0 : 1), true);
        const std::vector<Leg> more = legs_of(hops);
        if (!more.empty()) {
            last.to = more.front().to;
            legs.insert(legs.end(), more.begin() + 1, more.end());
            use(hops);
        }
        break;
    }
}

double RailNet::to_track(const Spot& at, double height) const {
    double nearest = kCell;  // nothing in the cells round this one means at least that far
    const auto [cx, cz] = cell_of(at.x, at.z);
    for (int dx = -1; dx <= 1; ++dx) {
        for (int dz = -1; dz <= 1; ++dz) {
            const auto cell = cells_.find({cx + dx, cz + dz});
            if (cell == cells_.end()) {
                continue;
            }
            for (const auto& [e, i] : cell->second) {
                const Spot& p = point(tracks_[static_cast<std::size_t>(edges_[static_cast<std::size_t>(e)].track)], i);
                if (std::abs(p.y - at.y) < height) {
                    nearest = std::min(nearest, std::hypot(p.x - at.x, p.z - at.z));
                }
            }
        }
    }
    return nearest;
}

std::set<std::string> RailNet::platform_names() const {
    std::set<std::string> names;
    for (const auto& [key, p] : platforms_) {
        names.insert(p.station + " " + (p.number.empty() ? std::to_string(p.track) : p.number));
    }
    return names;
}

Route RailNet::route(const std::vector<Leg>& legs, double train_length) const {
    Route r;
    r.legs = legs;
    struct Origin {
        int track, point;
        bool forward;
    };
    std::vector<Origin> origin;
    std::vector<Spot> points;
    for (const Leg& leg : legs) {
        const RailPlan::Track& track = tracks_[static_cast<std::size_t>(leg.track)];
        const int step = leg.to > leg.from ? 1 : -1;
        for (int i = leg.from;; i += step) {
            const Spot& p = point(track, i);
            if (points.empty() || std::hypot(points.back().x - p.x, points.back().z - p.z) > 0.2) {
                points.push_back(p);
                origin.push_back({leg.track, i, step > 0});
            }
            if (i == leg.to) {
                break;
            }
        }
    }
    const auto n = static_cast<std::ptrdiff_t>(points.size());
    // The ground comes in half blocks and the map's lines in straight pieces; a train rolls smoothly over both.
    for (std::ptrdiff_t i = 0; i < n; ++i) {
        const auto mean = [&](std::ptrdiff_t reach) {
            reach = std::min({reach, i, n - 1 - i});
            Spot sum{};
            for (std::ptrdiff_t k = i - reach; k <= i + reach; ++k) {
                const Spot& p = points[static_cast<std::size_t>(k)];
                sum = {sum.x + p.x, sum.y + p.y, sum.z + p.z};
            }
            const auto count = static_cast<double>(2 * reach + 1);
            return Spot{sum.x / count, sum.y / count, sum.z / count};
        };
        const Spot flat = mean(3), high = mean(6);
        r.path.add({flat.x, high.y, flat.z});
    }
    const double length = r.path.length();
    const auto index = [&](double s) { return r.path.index_at(std::clamp(s, 0.0, length)); };

    // Speed: of the track and its bends, under every part of the train; and in time for what comes.
    std::vector<double> own(points.size());
    for (std::size_t i = 0; i < points.size(); ++i) {
        constexpr double kLook = 10;
        const double s = r.path.travelled[i];
        const Pose a = r.path.at(std::max(0.0, s - kLook)), b = r.path.at(std::min(length, s + kLook));
        const double bend = std::acos(std::clamp(a.along_x * b.along_x + a.along_z * b.along_z, -1.0, 1.0));
        own[i] = std::min(tracks_[static_cast<std::size_t>(origin[i].track)].speed, bend > 0.01 ? std::max(5.0, std::sqrt(kSidelong * 2 * kLook / bend)) : 99.0);
    }
    r.limit.resize(points.size());
    for (std::size_t i = 0, rear = 0; i < points.size(); ++i) {
        while (r.path.travelled[rear] < r.path.travelled[i] - train_length) {
            ++rear;
        }
        r.limit[i] = *std::min_element(own.begin() + static_cast<std::ptrdiff_t>(rear), own.begin() + static_cast<std::ptrdiff_t>(i) + 1);
    }
    for (std::size_t i = points.size() - 1; i-- > 0;) {
        r.limit[i] = std::min(r.limit[i], std::sqrt(r.limit[i + 1] * r.limit[i + 1] + 2 * kEaseOff * (r.path.travelled[i + 1] - r.path.travelled[i])));
    }

    // Where another track in use lies too near, nobody waits.
    std::vector<int> foul(points.size() + 1, 0);
    for (std::size_t i = 0; i < points.size(); ++i) {
        const Spot& p = r.path.points[i];
        bool near = false;
        const auto [cx, cz] = cell_of(p.x, p.z);
        for (int dx = -1; dx <= 1; ++dx) {
            for (int dz = -1; dz <= 1; ++dz) {
                const auto cell = cells_.find({cx + dx, cz + dz});
                if (cell == cells_.end() || near) {
                    continue;
                }
                near = std::ranges::any_of(cell->second, [&](const std::pair<int, int>& other) {
                    const Edge& edge = edges_[static_cast<std::size_t>(other.first)];
                    const Spot& o = point(tracks_[static_cast<std::size_t>(edge.track)], other.second);
                    return edge.used && std::hypot(o.x - p.x, o.z - p.z) < kClear && std::abs(o.y - p.y) < kAbove && std::ranges::none_of(legs, [&](const Leg& l) {
                        return l.track == edge.track && other.second >= std::min(l.from, l.to) && other.second <= std::max(l.from, l.to);
                    });
                });
            }
        }
        foul[i + 1] = foul[i] + (near ? 1 : 0);
    }
    const auto may_wait = [&](double front) {
        return front - train_length > 1 && front < length - 1 && foul[index(front + 1) + 1] == foul[index(front - train_length - 2)];
    };

    int longest = 0;  // of the platforms at the last station
    for (std::size_t i = 0; i < points.size(); ++i) {
        for (const auto& [key, p] : platforms_) {
            if (p.track != tracks_[static_cast<std::size_t>(origin[i].track)].id || origin[i].point != (p.from + p.to) / 2) {
                continue;
            }
            // As near as possible to the platform's middle.
            constexpr int kShift = 40;
            for (int off = 0; off <= 2 * kShift; ++off) {
                const double front = r.path.travelled[i] + train_length / 2 + (off % 2 == 0 ? off / 2 : -(off + 1) / 2);
                if (may_wait(front)) {
                    // At one station a train stops once, at the longer platform.
                    constexpr double kOneStation = 600;
                    const RailStop stop{front, origin[i].forward ? p.side : -p.side, p.station, p.number};
                    if (r.stops.empty() || front > r.stops.back().front + (p.station == r.stops.back().station ? kOneStation : train_length)) {
                        r.stops.push_back(stop);
                        longest = p.to - p.from;
                    } else if (p.to - p.from > longest) {
                        r.stops.back() = stop;
                        longest = p.to - p.from;
                    }
                    break;
                }
            }
        }
    }
    for (const RailStop& s : r.stops) {
        r.halts.push_back(s.front);
    }
    double last = -1e9;
    for (std::size_t i = 0; i < points.size(); ++i) {
        const double s = r.path.travelled[i];
        if (!may_wait(s)) {
            continue;
        }
        const bool ends = i + 1 == points.size() || !may_wait(r.path.travelled[i + 1]);
        if (ends || s - last > kSignalsEvery) {
            // Not a few blocks before or behind a stop.
            if (std::ranges::none_of(r.stops, [&](const RailStop& stop) { return std::abs(stop.front - s) < (ends ? 3 : 60); })) {
                r.halts.push_back(s);
            }
            last = s;
        }
    }
    std::ranges::sort(r.halts);
    const auto main_part = std::ranges::max_element(legs, {}, [](const Leg& l) { return std::abs(l.to - l.from); });
    r.line = tracks_[static_cast<std::size_t>(main_part->track)].name;
    return r;
}

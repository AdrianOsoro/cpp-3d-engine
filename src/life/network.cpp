#include "life/network.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>

#include "core/noise.hpp"
#include "life/places.hpp"
#include "life/real_roads.hpp"

namespace {

constexpr double kStreetSpeed = 7, kBoulevardSpeed = 9, kFreewaySpeed = 16, kPavedSpeed = 11, kDirtSpeed = 5, kOldTownSpeed = 1.8;
constexpr double kSideways = 2.2;       // how hard a vehicle may lean into a bend, blocks/s^2
constexpr double kLeastSpeed = 2.4;
constexpr double kVehicleRoom = 3.2;    // centre to centre, so that two vehicles pass each other
constexpr double kTramRoom = 2.75;      // the same for two trams, whose tracks lie closer together
constexpr double kLongestTrim = 70;     // two roads that leave a junction side by side part within this distance
constexpr double kSideBySide = 26;      // roads that take longer than this to part are not joined: one of them ends there
constexpr double kTurnRoom = 3.5;       // more room than that beside a road's end, to turn round
constexpr double kNearJunction = 6;     // vehicles follow the road until this close to a junction's middle
constexpr double kSameEnd = 6;          // ends of lines this close belong to one junction
constexpr double kStretch = 12;
constexpr double kShortestLane = 14;
constexpr int kBridgeCell = 16;

double distance(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

double speed_of(Way way) {
    switch (way) {
        case Way::freeway: return kFreewaySpeed;
        case Way::paved: return kPavedSpeed;
        case Way::dirt: return kDirtSpeed;
        case Way::boulevard: return kBoulevardSpeed;
        case Way::old_town: return kOldTownSpeed;
        default: return kStreetSpeed;
    }
}

// Towards the kerb, as seen in the direction of travel.
Spot beside(const Pose& p, double out) {
    const double right = kKerbSide * out;
    return {p.at.x - p.along_z * right, p.at.y, p.at.z + p.along_x * right};
}

double degrees_between(const Pose& a, const Pose& b) {
    return std::acos(std::clamp(a.along_x * b.along_x + a.along_z * b.along_z, -1.0, 1.0)) * 180 / std::numbers::pi;
}

// Speeds along a path, slower where it bends; returns the tightest radius.
double limit_speeds(Lane& lane, double speed) {
    const auto& points = lane.path.points;
    const auto n = static_cast<std::ptrdiff_t>(points.size());
    lane.limit.assign(points.size(), static_cast<float>(speed));
    double tightest = 1e9;
    for (std::ptrdiff_t i = 0; i < n; ++i) {
        const auto index = static_cast<std::size_t>(i);
        const double s = lane.path.travelled[index];
        const double back = std::max(0.0, s - 3), ahead = std::min(lane.path.length(), s + 3);
        const double bend = degrees_between(lane.path.at(back), lane.path.at(ahead)) * std::numbers::pi / 180;
        if (bend > 0.02 && ahead - back > 1) {
            const double radius = (ahead - back) / bend;
            tightest = std::min(tightest, radius);
            lane.limit[index] = static_cast<float>(std::clamp(std::sqrt(kSideways * radius), kLeastSpeed, speed));
        }
    }
    return tightest;
}

}  // namespace

void add_curve(Path& path, const Pose& from, const Pose& to) {
    const double reach = distance(from.at, to.at);
    if (reach < 0.5) {
        return;
    }
    // Gives nearly a circle for a quarter turn, and a straight line for a straight one.
    const double k = reach * lerp(0.34, 0.39, clamp01(degrees_between(from, to) / 90));
    const Spot a = from.at, d = to.at;
    const Spot b{a.x + from.along_x * k, 0, a.z + from.along_z * k}, c{d.x - to.along_x * k, 0, d.z - to.along_z * k};
    const int pieces = std::max(2, static_cast<int>(reach * 1.6));
    for (int i = 0; i <= pieces; ++i) {
        const double t = static_cast<double>(i) / pieces, u = 1 - t;
        const auto mix = [&](double p, double q, double r, double s) { return u * u * u * p + 3 * u * u * t * q + 3 * u * t * t * r + t * t * t * s; };
        path.add({mix(a.x, b.x, c.x, d.x), lerp(a.y, d.y, t), mix(a.z, b.z, c.z, d.z)});
    }
}

RegionKey region_of(double x, double z) {
    return {static_cast<int>(std::floor(x / region_size)), static_cast<int>(std::floor(z / region_size))};
}

double step_height(double road_height) { return std::floor(road_height) + (road_height - std::floor(road_height) >= 0.5 ? 1.5 : 1.0); }

void Path::add(const Spot& p) {
    if (points.empty()) {
        points.push_back(p);
        travelled.push_back(0);
        return;
    }
    const double step = distance(points.back(), p);
    if (step > 1e-3) {
        points.push_back(p);
        travelled.push_back(travelled.back() + step);
    }
}

std::size_t Path::index_at(double distance_along) const {
    const auto after = std::ranges::upper_bound(travelled, distance_along);
    const auto index = after == travelled.begin() ? 0 : after - travelled.begin() - 1;
    return static_cast<std::size_t>(index);
}

Pose Path::at(double distance_along) const {
    const std::size_t i = std::min(index_at(distance_along), points.size() - 2);
    const Spot& a = points[i];
    const Spot& b = points[i + 1];
    const double step = travelled[i + 1] - travelled[i];
    const double t = (distance_along - travelled[i]) / step;
    return {{lerp(a.x, b.x, t), lerp(a.y, b.y, clamp01(t)), lerp(a.z, b.z, t)}, (b.x - a.x) / step, (b.z - a.z) / step};
}

int Junction::phase(double time) const {
    double round = 0;
    for (const double seconds : kPhaseSeconds) {
        round += seconds;
    }
    double t = std::fmod(time + head_start, round);
    for (int i = 0; i < kSignalPhases; ++i) {
        t -= kPhaseSeconds[static_cast<std::size_t>(i)];
        if (t < 0) {
            return i;
        }
    }
    return kSignalPhases - 1;
}

double Junction::left_in_phase(double time) const {
    double round = 0;
    for (const double seconds : kPhaseSeconds) {
        round += seconds;
    }
    double t = std::fmod(time + head_start, round);
    for (const double seconds : kPhaseSeconds) {
        t -= seconds;
        if (t < 0) {
            return -t;
        }
    }
    return 0;
}

Network::Network(std::uint64_t seed, std::shared_ptr<const RealRoads> real) : world_seed_(seed), seed_(stream_seed(seed, "life network")), real_(std::move(real)), atlas_(seed) {}
Network::~Network() = default;

const WalkPlan* Network::walks(RegionKey region) const {
    const auto found = walks_.find(region);
    return found == walks_.end() ? nullptr : found->second.get();
}

const WorkPlan* Network::work(RegionKey region) const {
    const auto found = work_.find(region);
    return found == work_.end() ? nullptr : found->second.get();
}

bool Network::prepare(RegionKey region) {
    if (!real_ || regions_.contains(region) || !real_->has(region)) {
        return true;
    }
    if (real_->at_once()) {
        return real_->is_due(region);  // add_region makes the plan
    }
    if (const auto found = coming_.find(region); found != coming_.end()) {
        return found->second.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }
    // One at a time, for each needs much memory for a moment. One that is ready but no longer wanted, because the player
    // has passed it, is kept and stands in nobody's way.
    if (std::ranges::all_of(coming_, [](const auto& other) { return other.second.wait_for(std::chrono::seconds(0)) == std::future_status::ready; })) {
        coming_.emplace(region, std::async(std::launch::async, [real = real_, region] { return real->plan(region); }));
    }
    return false;
}

// Junctions of the real map can lie so close together that vehicles in one are in the way of those in the other.
// Degrees from which on a long vehicle needs more than its lane.
constexpr double kSwingsOut = 8;

void Network::find_near(std::size_t first) {
    struct Box {
        double x0 = 1e9, z0 = 1e9, x1 = -1e9, z1 = -1e9;
        bool apart(const Box& b) const { return x0 > b.x1 + kVehicleRoom || b.x0 > x1 + kVehicleRoom || z0 > b.z1 + kVehicleRoom || b.z0 > z1 + kVehicleRoom; }
    };
    std::map<int, Box> of_turn;
    std::vector<Box> of_junction(junctions_.size());
    for (std::size_t j = 0; j < junctions_.size(); ++j) {
        for (const int t : junctions_[j].turns) {
            Box& box = of_turn[t];
            for (const Spot& p : lanes_[static_cast<std::size_t>(t)].path.points) {
                for (Box* b : {&box, &of_junction[j]}) {
                    *b = {std::min(b->x0, p.x), std::min(b->z0, p.z), std::max(b->x1, p.x), std::max(b->z1, p.z)};
                }
            }
        }
    }
    const auto meet = [&](int a, int b) {
        const Lane &one = lanes_[static_cast<std::size_t>(a)], &two = lanes_[static_cast<std::size_t>(b)];
        // One after the other on the same way: there the second simply stays behind.
        return one.to != two.from && two.to != one.from && !of_turn[a].apart(of_turn[b]) && in_conflict(a, b, false);
    };
    for (std::size_t b = first; b < junctions_.size(); ++b) {
        for (std::size_t a = 0; a < b; ++a) {
            // Trams ask for each of the streets' junctions by themselves.
            const auto is_switch = [&](std::size_t j) { return !junctions_[j].turns.empty() && lanes_[static_cast<std::size_t>(junctions_[j].turns.front())].way == Way::tram; };
            if (is_switch(a) != is_switch(b) || of_junction[a].apart(of_junction[b]) ||
                !std::ranges::any_of(junctions_[a].turns, [&](int t) { return std::ranges::any_of(junctions_[b].turns, [&](int u) { return meet(t, u); }); })) {
                continue;
            }
            junctions_[a].near.push_back(static_cast<int>(b));
            junctions_[b].near.push_back(static_cast<int>(a));
            junctions_[a].flows = junctions_[b].flows = false;
        }
    }
}

void Network::find_ends() {
    for (Lane& l : lanes_) {
        // A track that ends has no place to turn round.
        l.leads_nowhere = l.closed || (l.way == Way::tram && !l.is_turn() && l.turns.empty() && !l.hands_to && l.turns_back < 0);
    }
    for (const auto& [key, id] : handed_over_) {
        Lane& l = lanes_[static_cast<std::size_t>(id)];
        // Only once it is known what the next region has.
        l.leads_nowhere = l.closed || (l.turns.empty() && l.hands_to && (regions_.contains(*l.hands_to) || !real_->has(*l.hands_to)));
    }
    for (bool again = true; again;) {
        again = false;
        for (Lane& l : lanes_) {
            if (!l.is_turn() && !l.leads_nowhere && !l.turns.empty() && std::ranges::all_of(l.turns, [&](int t) { return lanes_[static_cast<std::size_t>(lanes_[static_cast<std::size_t>(t)].to)].leads_nowhere; })) {
                l.leads_nowhere = again = true;
            }
            // A terminus that cannot be left is not driven into either.
            if (!l.leads_nowhere && l.turns_back >= 0 && lanes_[static_cast<std::size_t>(l.turns_back)].leads_nowhere) {
                l.leads_nowhere = again = true;
            }
        }
    }
}

void Network::add_real_region(RegionKey region, RoadPlan plan) {
    const std::size_t first = junctions_.size(), first_lane = lanes_.size();
    walks_[region] = std::make_unique<WalkPlan>(std::move(plan.walks));
    work_[region] = std::make_unique<WorkPlan>(std::move(plan.work));
    std::vector<int> ids;
    const auto hand_over = [&](int from, int to) {
        const int id = static_cast<int>(junctions_.size());
        const Path &a = lanes_[static_cast<std::size_t>(from)].path, &b = lanes_[static_cast<std::size_t>(to)].path;
        junctions_.push_back({b.points.front(), {}, false, true, false, false, 0, region, {}});
        junctions_by_region_[region].push_back(id);
        Path path;
        path.add(a.points.back());
        path.add(b.points.front());
        add_turn(id, from, to, std::move(path), -1);
    };
    for (RoadPlan::Piece& piece : plan.pieces) {
        limit_speeds(piece.lane, piece.speed);
        ids.push_back(add_lane(std::move(piece.lane)));
        const int id = ids.back();
        if (piece.to) {
            const auto key = std::tuple(piece.to->way, piece.to->cut, piece.to->lane);
            handed_over_[key] = id;
            if (const auto other = taken_over_.find(key); other != taken_over_.end()) {
                hand_over(id, other->second);
            }
        }
        if (piece.from) {
            const auto key = std::tuple(piece.from->way, piece.from->cut, piece.from->lane);
            taken_over_[key] = id;
            if (const auto other = handed_over_.find(key); other != handed_over_.end()) {
                hand_over(other->second, id);
            }
        }
    }
    for (const int id : ids) {
        int& back = lanes_[static_cast<std::size_t>(id)].turns_back;
        back = back < 0 ? -1 : ids[static_cast<std::size_t>(back)];  // the plan counts its own pieces
    }
    for (RoadPlan::Meeting& m : plan.meetings) {
        const int id = static_cast<int>(junctions_.size());
        const std::uint64_t hash = hash_at(seed_, static_cast<int>(m.at.x), 0, static_cast<int>(m.at.z));
        junctions_.push_back({m.at, {}, m.signals, m.flows, false, false, static_cast<double>(hash % 310) / 10, region, {}});
        junctions_by_region_[region].push_back(id);
        for (RoadPlan::Turn& t : m.turns) {
            const int turn = add_turn(id, ids[static_cast<std::size_t>(t.from)], ids[static_cast<std::size_t>(t.to)], std::move(t.path), t.north_south);
            lanes_[static_cast<std::size_t>(turn)].rank = t.rank;
            lanes_[static_cast<std::size_t>(turn)].walked = std::move(t.walked);
            lanes_[static_cast<std::size_t>(turn)].real = true;
        }
        // Round a corner, vehicles side by side come into each other's way; there they go one after the other.
        const auto& turns = junctions_[static_cast<std::size_t>(id)].turns;
        const bool open = std::ranges::all_of(turns, [&](int t) {
            return std::abs(lanes_[static_cast<std::size_t>(t)].bend) <= kSwingsOut && std::ranges::none_of(turns, [&](int u) { return u != t && in_conflict(t, u, false); });
        });
        junctions_[static_cast<std::size_t>(id)].flows = m.flows && open;
    }
    find_near(first);
    find_ends();
    tracks_.add(lanes_, junctions_, first_lane);
}

const std::vector<Stretch>& Network::stretches(RegionKey region) const {
    static const std::vector<Stretch> none;
    const auto found = stretches_.find(region);
    return found == stretches_.end() ? none : found->second;
}

const std::vector<int>& Network::junctions_in(RegionKey region) const {
    static const std::vector<int> none;
    const auto found = junctions_by_region_.find(region);
    return found == junctions_by_region_.end() ? none : found->second;
}

const std::vector<std::shared_ptr<const Highway>>& Network::roads(RegionKey region) const {
    static const std::vector<std::shared_ptr<const Highway>> none;
    const auto found = roads_.find(region);
    return found == roads_.end() ? none : found->second;
}

bool Network::near_bridge(double x, double z) const {
    const int cx = static_cast<int>(std::floor(x / kBridgeCell)), cz = static_cast<int>(std::floor(z / kBridgeCell));
    for (int i = -1; i <= 1; ++i) {
        for (int k = -1; k <= 1; ++k) {
            if (bridges_.contains({cx + i, cz + k})) {
                return true;
            }
        }
    }
    return false;
}

void Network::add_region(RegionKey region) {
    if (!regions_.insert(region).second) {
        return;
    }
    if (real_) {
        if (const auto found = coming_.find(region); found != coming_.end()) {
            RoadPlan plan = found->second.get();
            coming_.erase(found);
            add_real_region(region, std::move(plan));
        } else if (real_->has(region)) {
            add_real_region(region, real_->plan(region));
        }
        return;
    }
    const auto [rx, rz] = region;
    if (is_old_town(region)) {
        // The seed goes in the same way as in generate_capital, so this is the city that was built.
        capital_ = std::make_unique<CityPlan>(plan_city(Land(world_seed_), world_seed_));
        for (const Road& road : capital_->roads) {
            if (road.use != Use::main_road) {
                continue;
            }
            Line line{Way::old_town, {old_town::cart_lane * (road.width >= 8 ? 1.6 : 1.3)}, {}, kOldTownSpeed, {}};
            const auto finish = [&] {
                if (line.middle.length() > kShortestLane) {
                    add_line(line);
                }
                line.middle = {};
            };
            for (std::size_t i = 0; i < road.samples.size(); i += 2) {
                const RoadSample& s = road.samples[i];
                if (old_town::in_market(s.x, s.z)) {
                    finish();
                } else {
                    line.middle.add({s.x, s.height + 1, s.z});
                }
            }
            finish();
        }
    } else if (const auto site = atlas_.city(rx, rz)) {
        add_streets(region, *site);
    }

    roads_[region] = atlas_.roads(rx, rz);
    for (const auto& road : roads_[region]) {
        for (const RoadPoint& p : road->points) {
            if (p.carried == Carried::bridge) {
                bridges_.insert({static_cast<int>(std::floor(p.x / kBridgeCell)), static_cast<int>(std::floor(p.z / kBridgeCell))});
            }
        }
        // Named one by one, so that a new kind of way, such as a railway, never gets cars and carts by accident. Ramps and
        // lanes through rest areas still need merging and leaving before they can carry traffic.
        if (road->kind != RoadKind::freeway && road->kind != RoadKind::paved && road->kind != RoadKind::dirt) {
            continue;
        }
        const RoadPoint& a = road->points.front();
        const RoadPoint& b = road->points.back();
        const auto whole = [](double v) { return static_cast<int>(std::lround(v)); };
        if (!known_roads_.insert({static_cast<int>(road->kind), whole(a.x), whole(a.z), whole(b.x), whole(b.z), whole(a.height)}).second) {
            continue;
        }
        // The last road to the capital's gates is for carts and riders only.
        const bool to_the_gate = road->kind == RoadKind::paved && rz == 0 && std::abs(rx) == 1 &&
                                 (std::abs(a.x - (region_size + 1.0)) < 2 || std::abs(a.x + 2) < 2);
        Line line;
        line.way = to_the_gate ? Way::old_town : road->kind == RoadKind::freeway ? Way::freeway : road->kind == RoadKind::paved ? Way::paved : Way::dirt;
        line.speed = speed_of(line.way);
        if (line.way == Way::freeway) {
            line.lanes.assign(country::freeway_lanes.begin(), country::freeway_lanes.end());
        } else if (line.way == Way::dirt) {
            line.lanes.assign(country::dirt_lanes.begin(), country::dirt_lanes.end());
        } else {
            line.lanes.assign(country::paved_lanes.begin(), country::paved_lanes.end());
        }
        for (const RoadPoint& p : road->points) {
            line.middle.add({p.x, p.height + 1, p.z});
        }
        add_line(std::move(line));
    }

    // Join the ends that lie in this region: every line that reaches one is known by now.
    std::vector<LooseEnd> here, elsewhere;
    for (LooseEnd& end : loose_) {
        const double x0 = rx * region_size, z0 = rz * region_size;
        const bool city = atlas_.city(rx, rz).has_value();
        const double slack = city ? 2 : 0;  // a city's streets end on its very border
        const bool inside = end.at.x >= x0 - slack && end.at.x < x0 + region_size + slack && end.at.z >= z0 - slack && end.at.z < z0 + region_size + slack;
        (inside ? here : elsewhere).push_back(std::move(end));
    }
    loose_ = std::move(elsewhere);
    while (!here.empty()) {
        std::vector<LooseEnd> group, others;
        const Spot at = here.front().at;
        for (LooseEnd& end : here) {
            (distance(end.at, at) < kSameEnd ? group : others).push_back(std::move(end));
        }
        here = std::move(others);
        join(std::move(group), region);
    }
}

// The distance from a place to a line's middle, not counting pieces near its ends.
double Network::closest(const Line& line, const Spot& p, double skip_from_start, double skip_from_end) const {
    double best = 1e9;
    const auto& points = line.middle.points;
    const double last = line.middle.length() - skip_from_end;
    for (std::size_t i = 0; i < points.size();) {
        const double away = distance(points[i], p);
        if (line.middle.travelled[i] >= skip_from_start && line.middle.travelled[i] <= last && std::abs(points[i].y - p.y) < 5) {
            best = std::min(best, away);
        }
        // Points are about a block apart, so far ones can be skipped.
        i += std::max<std::size_t>(1, static_cast<std::size_t>(std::max(0.0, (away - 30) / 1.2)));
    }
    return best;
}

int Network::add_lane(Lane lane) {
    const int id = static_cast<int>(lanes_.size());
    if (!lane.is_turn()) {
        for (double s = lane.begin; s + kStretch <= lane.end; s += kStretch) {
            const Stretch stretch{id, s, s + kStretch, lane.path.at(s + kStretch / 2).at};
            stretches_[region_of(stretch.middle.x, stretch.middle.z)].push_back(stretch);
        }
    }
    lanes_.push_back(std::move(lane));
    return id;
}

// Cuts a new line where it would run into one that is already there, and makes lanes on what is left.
void Network::add_line(Line line) {
    const int id = static_cast<int>(lines_.size());
    const std::size_t n = line.middle.points.size();
    std::vector<bool> blocked(n, false);
    for (const Line& other : lines_) {
        const double room = line.lanes.back() + other.lanes.back() + kVehicleRoom + kTurnRoom;
        const Spot &a = line.middle.points.front(), &b = line.middle.points.back();
        const Spot &c = other.middle.points.front(), &d = other.middle.points.back();
        // Lines that share an end part there; the junction takes care of that.
        const double skip_start = distance(a, c) < kSameEnd || distance(a, d) < kSameEnd ? kLongestTrim : 0;
        const double skip_end = distance(b, c) < kSameEnd || distance(b, d) < kSameEnd ? kLongestTrim : 0;
        const double other_start = distance(c, a) < kSameEnd || distance(c, b) < kSameEnd ? kLongestTrim : 0;
        const double other_end = distance(d, a) < kSameEnd || distance(d, b) < kSameEnd ? kLongestTrim : 0;
        for (std::size_t i = 0; i < n; i += 2) {
            const double s = line.middle.travelled[i];
            if (s < skip_start || s > line.middle.length() - skip_end) {
                continue;
            }
            const double away = closest(other, line.middle.points[i], other_start, other_end);
            if (away < room) {
                for (std::size_t k = i > 2 ? i - 2 : 0; k < std::min(n, i + 3); ++k) {
                    blocked[k] = true;
                }
            } else if (away < 1e8) {  // else the other is only near at another height, which can change at the next point
                i += static_cast<std::size_t>(std::max(0.0, (away - room) / 2.6)) & ~std::size_t{1};
            }
        }
    }
    lines_.push_back(std::move(line));
    for (std::size_t first = 0; first < n;) {
        if (blocked[first]) {
            ++first;
            continue;
        }
        std::size_t last = first;
        while (last + 1 < n && !blocked[last + 1]) {
            ++last;
        }
        add_span(id, first, last, first == 0, last == n - 1);
        first = last + 1;
    }
}

void Network::add_span(int line_id, std::size_t first, std::size_t last, bool start_is_loose, bool end_is_loose) {
    const Path middle = lines_[static_cast<std::size_t>(line_id)].middle;
    if (middle.travelled[last] - middle.travelled[first] < kShortestLane) {
        return;
    }
    LooseEnd start{line_id, true, middle.points[first], {}, {}, 0}, end{line_id, false, middle.points[last], {}, {}, 0};
    const std::vector<double> offsets = lines_[static_cast<std::size_t>(line_id)].lanes;
    for (std::size_t number = 0; number < offsets.size(); ++number) {
        for (const bool forwards : {true, false}) {
            Lane lane;
            lane.way = lines_[static_cast<std::size_t>(line_id)].way;
            lane.number = static_cast<int>(number);
            for (std::size_t i = first; i <= last; ++i) {
                const std::size_t from = forwards ? i : first + last - i;
                Pose pose = middle.at(middle.travelled[from]);
                if (from > 0 && from + 1 < middle.points.size()) {
                    // The direction at a point is the average of the pieces on either side.
                    const Spot &p = middle.points[from - 1], &q = middle.points[from + 1];
                    const double step = std::max(1e-6, distance(p, q));
                    pose.along_x = (q.x - p.x) / step;
                    pose.along_z = (q.z - p.z) / step;
                }
                pose.at = middle.points[from];
                lane.path.add(beside(pose, forwards ? offsets[number] : -offsets[number]));
            }
            lane.end = lane.path.length();
            limit_speeds(lane, lines_[static_cast<std::size_t>(line_id)].speed);
            const int id = add_lane(std::move(lane));
            lines_[static_cast<std::size_t>(line_id)].made.push_back(id);
            (forwards ? start.leaving : start.arriving).push_back(id);
            (forwards ? end.arriving : end.leaving).push_back(id);
        }
    }
    for (auto& [end_here, loose] : {std::pair{&start, start_is_loose}, std::pair{&end, end_is_loose}}) {
        if (loose) {
            leave_loose(*end_here);
        } else {
            join({*end_here}, region_of(end_here->at.x, end_here->at.z));
        }
    }
}

int Network::add_turn(int junction, int from, int to, Path path, int north_south) {
    Lane turn;
    turn.path = std::move(path);
    turn.end = turn.path.length();
    turn.from = from;
    turn.to = to;
    turn.junction = junction;
    turn.north_south = north_south;
    const Lane &a = lanes_[static_cast<std::size_t>(from)], &b = lanes_[static_cast<std::size_t>(to)];
    turn.way = a.way;
    turn.bend = degrees_between(a.path.at(a.end), b.path.at(b.begin));
    turn.radius = limit_speeds(turn, std::max(a.limit_at(a.end), b.limit_at(b.begin)));
    const int id = add_lane(std::move(turn));
    lanes_[static_cast<std::size_t>(from)].turns.push_back(id);
    lanes_[static_cast<std::size_t>(from)].junction = junction;
    junctions_[static_cast<std::size_t>(junction)].turns.push_back(id);
    return id;
}

Path half_circle(const Pose& start, const Pose& goal) {
    const double radius = distance(start.at, goal.at) / 2;
    const Spot middle{(start.at.x + goal.at.x) / 2, 0, (start.at.z + goal.at.z) / 2};
    Path path;
    constexpr int kPieces = 10;
    for (int i = 0; i <= kPieces; ++i) {
        const double t = i * std::numbers::pi / kPieces;
        const double side = std::cos(t), out = std::sin(t) * radius;
        path.add({middle.x + (start.at.x - middle.x) * side + start.along_x * out, lerp(start.at.y, goal.at.y, static_cast<double>(i) / kPieces),
                  middle.z + (start.at.z - middle.z) * side + start.along_z * out});
    }
    return path;
}

// At the end of the road.
void Network::turn_round(int junction, int from, int to) {
    const Lane &a = lanes_[static_cast<std::size_t>(from)], &b = lanes_[static_cast<std::size_t>(to)];
    add_turn(junction, from, to, half_circle(a.path.at(a.end), b.path.at(b.begin)), -1);
}

// The other roads that come together here may not be known yet. Until they are, nobody drives as far as they could reach.
void Network::leave_loose(LooseEnd end) {
    for (const bool arrives : {true, false}) {
        for (const int id : arrives ? end.arriving : end.leaving) {
            Lane& l = lanes_[static_cast<std::size_t>(id)];
            const double room = std::clamp((l.path.length() - kShortestLane) / 2, 0.0, kLongestTrim);
            if (arrives) {
                l.end = l.path.length() - room;
            } else {
                l.begin = room;
            }
        }
    }
    loose_.push_back(std::move(end));
}

void Network::join(std::vector<LooseEnd> ends, RegionKey region) {
    const auto line_of = [&](const LooseEnd& end) -> const Line& { return lines_[static_cast<std::size_t>(end.line)]; };
    // How far from its end a road is clear of another.
    const auto clear_from = [&](const LooseEnd& end, const LooseEnd& other, double more_room) {
        const Line &line = line_of(end), &crossed = line_of(other);
        const double room = line.lanes.back() + crossed.lanes.back() + kVehicleRoom + more_room;
        double clear = kNearJunction;
        for (double s = 0; s <= std::min(kLongestTrim, line.middle.length() / 2 - kShortestLane / 2); s += 1) {
            if (closest(crossed, line.middle.at(end.at_start ? s : line.middle.length() - s).at, 0, 0) < room) {
                clear = s + 1;
            }
        }
        return std::max(clear, kNearJunction);
    };
    const auto shorten = [&](const LooseEnd& end) {
        for (const int lane : end.arriving) {
            Lane& l = lanes_[static_cast<std::size_t>(lane)];
            l.end = std::max(l.path.length() - end.trim, l.begin + 1);
        }
        for (const int lane : end.leaving) {
            Lane& l = lanes_[static_cast<std::size_t>(lane)];
            l.begin = std::min(end.trim, l.end - 1);
        }
    };
    // Two roads that run side by side for long would make one endless junction, so the lesser of them ends before it.
    for (bool again = true; again;) {
        again = false;
        for (std::size_t i = 0; i < ends.size() && !again; ++i) {
            for (std::size_t k = 0; k < ends.size() && !again; ++k) {
                if (i == k || line_of(ends[i]).way < line_of(ends[k]).way || clear_from(ends[i], ends[k], 0) <= kSideBySide) {
                    continue;
                }
                LooseEnd lesser = ends[i];
                for (const LooseEnd& other : ends) {
                    lesser.trim = &other == &ends[i] ? lesser.trim : std::max(lesser.trim, clear_from(lesser, other, kTurnRoom));
                }
                shorten(lesser);
                ends.erase(ends.begin() + static_cast<std::ptrdiff_t>(i));
                join({lesser}, region);
                again = true;
            }
        }
    }
    const int id = static_cast<int>(junctions_.size());
    junctions_.push_back({ends.front().at, {}, false, false, false, false, 0, region, {}});
    junctions_by_region_[region].push_back(id);
    const auto is_old = [&](const LooseEnd& end) { return line_of(end).way == Way::old_town; };
    if (ends.size() > 1) {
        // Lanes stop where they are clear of the other roads.
        for (LooseEnd& end : ends) {
            end.trim = kNearJunction;
            for (const LooseEnd& other : ends) {
                end.trim = &other == &end ? end.trim : std::max(end.trim, clear_from(end, other, 0));
            }
        }
        // Nor may a sharp turn between two roads sweep over those who wait on, or have just reached, a third lane.
        for (const LooseEnd& from : ends) {
            for (const LooseEnd& to : ends) {
                if (&from == &to || is_old(from) != is_old(to)) {
                    continue;
                }
                for (const int a : from.arriving) {
                    for (const int b : to.leaving) {
                        const Lane &in = lanes_[static_cast<std::size_t>(a)], &out = lanes_[static_cast<std::size_t>(b)];
                        Path curve;
                        add_curve(curve, in.path.at(in.path.length() - kNearJunction), out.path.at(kNearJunction));
                        for (LooseEnd& end : ends) {
                            const double beside_it = 2 * lines_[static_cast<std::size_t>(end.line)].lanes.front() - 0.1;
                            const double room = &end == &from || &end == &to ? std::min(kVehicleRoom, beside_it) : kVehicleRoom;
                            for (const bool arrives : {true, false}) {
                                for (const int waiting : arrives ? end.arriving : end.leaving) {
                                    if (waiting == a || waiting == b) {
                                        continue;
                                    }
                                    const Lane& l = lanes_[static_cast<std::size_t>(waiting)];
                                    for (double d = end.trim; d <= std::min(kLongestTrim, l.path.length() - kShortestLane); d += 1) {
                                        const Spot p = l.path.at(arrives ? l.path.length() - d : d).at;
                                        if (std::ranges::any_of(curve.points, [&](const Spot& q) { return distance(p, q) < room; })) {
                                            end.trim = d + 1;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    for (const LooseEnd& end : ends) {
        shorten(end);
    }
    for (const LooseEnd& from : ends) {
        bool leads_on = false;
        for (const LooseEnd& to : ends) {
            if (&from == &to || is_old(from) != is_old(to)) {
                continue;
            }
            for (const int a : from.arriving) {
                for (const int b : to.leaving) {
                    const Lane &in = lanes_[static_cast<std::size_t>(a)], &out = lanes_[static_cast<std::size_t>(b)];
                    if (in.number != out.number && from.arriving.size() > 1 && to.leaving.size() > 1) {
                        continue;
                    }
                    // Along the road into the junction, a curve across it, and along the other road out of it.
                    Path path;
                    const double into = in.path.length() - kNearJunction, out_of = kNearJunction;
                    for (double s = in.end; s < into; s += 1) {
                        path.add(in.path.at(s).at);
                    }
                    add_curve(path, in.path.at(std::max(in.end, into)), out.path.at(std::min(out.begin, out_of)));
                    for (double s = out_of; s < out.begin; s += 1) {
                        path.add(out.path.at(s).at);
                    }
                    path.add(out.path.at(out.begin).at);
                    add_turn(id, a, b, std::move(path), -1);
                    leads_on = true;
                }
            }
        }
        if (!leads_on) {
            for (std::size_t i = 0; i < from.arriving.size(); ++i) {
                turn_round(id, from.arriving[i], from.leaving[i]);
            }
        }
    }
}

void Network::add_streets(RegionKey region, const CitySite& site) {
    using namespace streets;
    const double x0 = region.first * region_size, z0 = region.second * region_size, y = site.ground + 1;
    const auto true_line = [](int index) { return line(index) + centre; };
    // Lanes that arrive at and leave each crossing, by side: 0 north, 1 east, 2 south, 3 west.
    struct Arm {
        std::vector<int> arriving, leaving;
    };
    std::vector<std::array<Arm, 4>> arms(static_cast<std::size_t>(count * count));
    const auto arm = [&](int i, int k, int side) -> Arm& { return arms[static_cast<std::size_t>(i * count + k)][static_cast<std::size_t>(side)]; };

    // A straight piece of street between two places along it; `along` is measured from the region's corner.
    const auto piece = [&](bool north_south, int index, double from, double to, Arm* start, Arm* end) {
        const bool wide = is_boulevard(line(index));
        const std::vector<double> offsets = wide ? std::vector<double>(boulevard_lanes.begin(), boulevard_lanes.end()) : std::vector<double>(street_lanes.begin(), street_lanes.end());
        Line street{wide ? Way::boulevard : Way::street, offsets, {}, wide ? kBoulevardSpeed : kStreetSpeed, {}};
        const double across = true_line(index);
        const auto place = [&](double along) { return north_south ? Spot{x0 + across, y, z0 + along} : Spot{x0 + along, y, z0 + across}; };
        const int pieces = std::max(2, static_cast<int>(to - from));
        for (int i = 0; i <= pieces; ++i) {
            street.middle.add(place(lerp(from, to, static_cast<double>(i) / pieces)));
        }
        const int line_id = static_cast<int>(lines_.size());
        lines_.push_back(street);
        LooseEnd at_start{line_id, true, place(from), {}, {}, 0}, at_end{line_id, false, place(to), {}, {}, 0};
        for (std::size_t number = 0; number < offsets.size(); ++number) {
            for (const bool forwards : {true, false}) {
                Lane lane;
                lane.way = street.way;
                lane.number = static_cast<int>(number);
                for (int i = 0; i <= pieces; ++i) {
                    const Pose pose = street.middle.at(street.middle.travelled[static_cast<std::size_t>(forwards ? i : pieces - i)]);
                    lane.path.add(beside(pose, forwards ? offsets[number] : -offsets[number]));
                }
                lane.end = lane.path.length();
                lane.limit.assign(lane.path.points.size(), static_cast<float>(street.speed));
                const int id = add_lane(std::move(lane));
                lines_.back().made.push_back(id);
                (forwards ? at_start.leaving : at_start.arriving).push_back(id);
                (forwards ? at_end.arriving : at_end.leaving).push_back(id);
            }
        }
        for (const auto& [arm_here, end_here] : {std::pair{start, &at_start}, std::pair{end, &at_end}}) {
            if (arm_here != nullptr) {
                arm_here->arriving = end_here->arriving;
                arm_here->leaving = end_here->leaving;
            } else {
                leave_loose(*end_here);
            }
        }
    };

    for (const bool north_south : {true, false}) {
        for (int index = 0; index < count; ++index) {
            const bool through = leaves_city(line(index));
            const auto clear = [&](int crossing) { return edge(is_boulevard(line(crossing))) + stop_before; };
            const auto side_arm = [&](int crossing, int side) { return north_south ? &arm(index, crossing, side) : &arm(crossing, index, side); };
            const int back = north_south ? 0 : 3, ahead = north_south ? 2 : 1;
            if (through) {
                piece(north_south, index, 0, true_line(0) - clear(0), nullptr, side_arm(0, back));
                piece(north_south, index, true_line(count - 1) + clear(count - 1), region_size, side_arm(count - 1, ahead), nullptr);
            }
            for (int crossing = 0; crossing + 1 < count; ++crossing) {
                piece(north_south, index, true_line(crossing) + clear(crossing), true_line(crossing + 1) - clear(crossing + 1), side_arm(crossing, ahead), side_arm(crossing + 1, back));
            }
        }
    }

    for (int i = 0; i < count; ++i) {
        for (int k = 0; k < count; ++k) {
            const int id = static_cast<int>(junctions_.size());
            const std::uint64_t hash = hash_at(seed_, region.first * 16 + i, 0, region.second * 16 + k);
            junctions_.push_back({{x0 + true_line(i), y, z0 + true_line(k)}, {}, true, false, is_boulevard(line(i)), is_boulevard(line(k)), static_cast<double>(hash % 310) / 10, region, {}});
            junctions_by_region_[region].push_back(id);
            for (int side = 0; side < 4; ++side) {
                for (int quarter = 1; quarter <= 3; ++quarter) {
                    const Arm &from = arm(i, k, side), &to = arm(i, k, (side + quarter) & 3);
                    // Coming from the north one drives south: the next side clockwise is east, which is on the left.
                    // One turn is short and stays at the kerb; the other crosses those who come the other way.
                    const bool short_turn = quarter == (kDriveOnLeft ? 1 : 3), wide_turn = quarter == (kDriveOnLeft ? 3 : 1);
                    for (std::size_t a = 0; a < from.arriving.size(); ++a) {
                        for (std::size_t b = 0; b < to.leaving.size(); ++b) {
                            const bool fits = wide_turn    ? a == 0 && b == 0
                                              : short_turn ? a + 1 == from.arriving.size() && b + 1 == to.leaving.size()
                                                           : a == b;
                            if (!fits) {
                                continue;
                            }
                            const Lane &in = lanes_[static_cast<std::size_t>(from.arriving[a])], &out = lanes_[static_cast<std::size_t>(to.leaving[b])];
                            Path path;
                            add_curve(path, in.path.at(in.end), out.path.at(out.begin));
                            add_turn(id, from.arriving[a], to.leaving[b], std::move(path), side % 2 == 0 ? 1 : 0);
                        }
                    }
                }
            }
        }
    }
}

// Those that pass above or below are not in the way.
constexpr double kUnderBridge = 3.5;

bool Network::in_conflict(int turn, int other, bool long_vehicle) const {
    if (turn == other) {
        return false;  // one behind the other
    }
    const Lane &a = lanes_[static_cast<std::size_t>(turn)], &b = lanes_[static_cast<std::size_t>(other)];
    if (a.from == b.from || a.to == b.to || (long_vehicle && std::max(std::abs(a.bend), std::abs(b.bend)) > (a.real ? kSwingsOut : 20))) {
        return true;
    }
    for (double s = 0; s <= a.path.length(); s += 1) {
        const Spot p = a.path.at(s).at;
        for (double t = 0; t <= b.path.length(); t += 1) {
            const Spot q = b.path.at(t).at;
            if (distance(p, q) < (a.way == Way::tram ? kTramRoom : kVehicleRoom) && std::abs(p.y - q.y) < kUnderBridge) {
                return true;
            }
        }
    }
    return false;
}

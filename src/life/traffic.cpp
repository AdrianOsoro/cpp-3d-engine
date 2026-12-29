#include "life/traffic.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "life/places.hpp"

namespace {

constexpr double kBrake = 4;           // blocks/s^2, comfortable
constexpr double kSpeedUp = 2.2;
constexpr double kGap = 1.6;           // between bumpers when standing
constexpr double kHeadway = 0.7;       // seconds behind the one in front
constexpr double kObstacleRoom = 1.4;
constexpr int kCell = 8;
constexpr double kSharpestWay = 150;   // degrees; sharper than this is turning back
constexpr double kLoss = 1e9;
constexpr double kTurningBack = 8;     // room left free behind one that turns round at a road's end
constexpr double kComingTogether = 25;  // from this far before a track and a lane meet, they keep behind each other
constexpr double kFairWait = 12, kUnfairWait = 45;  // seconds; whoever waited this long goes before the others

std::pair<int, int> cell_of(double x, double z) { return {static_cast<int>(std::floor(x / kCell)), static_cast<int>(std::floor(z / kCell))}; }

// The speed from which it can still stop within this distance.
double stopping_speed(double distance) { return distance <= 0 ? 0 : std::sqrt(2 * kBrake * distance); }

// For vehicles with blue lights.
constexpr double kHeard = 45, kPassed = 14;      // from this far ahead of them others pull over, until they are this far past
constexpr double kPullOver = 0.7;
constexpr double kDrift = 1.1;                   // sideways, blocks a second
constexpr double kUrgentHaste = 1.35;
constexpr double kRoomToComeOut = 28;           // left before a junction for those who come out of it on the other side

// Where an urgent vehicle drives, from its lane's middle towards the kerb: between the lanes.
std::optional<double> corridor(const Lane& l) {
    if (l.real) {
        return std::nullopt;  // lanes of any width: it stays in its own
    }
    switch (l.way) {
        case Way::street: return -streets::street_lanes[0];
        case Way::paved: return -country::paved_lanes[0];
        case Way::boulevard:
        case Way::freeway: return l.number == 0 ? 2.0 : -2.0;
        default: return std::nullopt;
    }
}

}  // namespace

float yaw_of(double along_x, double along_z) { return static_cast<float>(std::atan2(-along_x, along_z) * 180 / std::numbers::pi); }

bool touch(const Body& a, const Body& b, double margin) {
    constexpr double kTall = 3.5;
    if (std::abs(a.middle.y - b.middle.y) > kTall) {
        return false;  // one passes over the other
    }
    const double ox = b.middle.x - a.middle.x, oz = b.middle.z - a.middle.z;
    // Two rectangles are apart if some side of either separates them.
    for (const auto& [x, z] : {std::pair{a.along_x, a.along_z}, std::pair{-a.along_z, a.along_x}, std::pair{b.along_x, b.along_z}, std::pair{-b.along_z, b.along_x}}) {
        const auto reach = [&](const Body& body) {
            return std::abs(body.along_x * x + body.along_z * z) * body.length / 2 + std::abs(-body.along_z * x + body.along_x * z) * body.width / 2;
        };
        if (std::abs(ox * x + oz * z) >= reach(a) + reach(b) + margin) {
            return false;
        }
    }
    return true;
}

std::optional<Spot> step_aside(const Body& tram, const Pose& somebody, bool onwards, double step) {
    // Beside it, as before it: in a bend its nose and its tail reach farther to the side than they do now.
    constexpr double kClose = 5, kBesideIt = 2.6, kAcross = 0.3;
    const double dx = somebody.at.x - tram.middle.x, dz = somebody.at.z - tram.middle.z;
    const double before = dx * tram.along_x + dz * tram.along_z - tram.length / 2, side = -dx * tram.along_z + dz * tram.along_x;
    if (std::abs(somebody.at.y - tram.middle.y) > 3 || before < -tram.length - 1 || before > kClose || std::abs(side) > kBesideIt) {
        return std::nullopt;
    }
    const double going = -somebody.along_x * tram.along_z + somebody.along_z * tram.along_x;
    const double to = (before > 0 && std::abs(going) > kAcross && onwards ? going : side) < 0 ? -1 : 1;
    const double most = std::min(step, std::max(0.0, kBesideIt + 0.05 - side * to));
    return Spot{somebody.at.x - tram.along_z * to * most, somebody.at.y, somebody.at.z + tram.along_x * to * most};
}

Traffic::Traffic(const Network& network, const Fleet& fleet, std::uint64_t seed) : network_(network), fleet_(fleet), rng_(stream_seed(seed, "traffic")) {}

// A place this far behind the vehicle's front, back along the lanes it came by.
Pose Traffic::behind(const Vehicle& v, double distance) const {
    double s = v.front - distance;
    for (std::size_t i = v.lanes.size(); i-- > 0;) {
        const Lane& l = lane(v.lanes[i]);
        if (s >= l.begin || i == 0) {
            Pose pose = l.path.at(s);
            pose.at.x -= pose.along_z * v.aside * kKerbSide;
            pose.at.z += pose.along_x * v.aside * kKerbSide;
            return pose;
        }
        s = lane(v.lanes[i - 1]).end - (l.begin - s);
    }
    return {};
}

Bodies Traffic::bodies(const Vehicle& v) const {
    const VehicleKind& k = kind(v);
    const auto between = [](const Spot& rear, const Spot& front, double ahead_of_middle, double length, double width) {
        const double dx = front.x - rear.x, dz = front.z - rear.z;
        const double base = std::max(1e-6, std::hypot(dx, dz));
        Body body;
        body.along_x = dx / base;
        body.along_z = dz / base;
        body.pitch = -std::atan2(front.y - rear.y, base) * 180 / std::numbers::pi;
        body.middle = {(front.x + rear.x) / 2 + body.along_x * ahead_of_middle, (front.y + rear.y) / 2, (front.z + rear.z) / 2 + body.along_z * ahead_of_middle};
        body.length = length;
        body.width = width;
        return body;
    };
    const double overhang = (k.length - k.wheelbase) / 2;
    Bodies out{between(behind(v, overhang + k.wheelbase).at, behind(v, overhang).at, 0, k.length, k.width), std::nullopt};
    if (!k.trailer_looks.empty()) {
        const Body& b = out.vehicle;
        const double to_hitch = k.length / 2 + VehicleKind::kHitchGap / 2;
        const Spot hitch{b.middle.x - b.along_x * to_hitch, behind(v, k.length + 0.2).at.y, b.middle.z - b.along_z * to_hitch};
        constexpr double kAxleFromBack = 1.7;
        const Spot axle = behind(v, k.whole_length() - kAxleFromBack).at;
        Body trailer = between(axle, hitch, 0, k.trailer_length, k.width);
        const double to_middle = VehicleKind::kHitchGap / 2 + k.trailer_length / 2;
        const double part = to_middle / std::max(1.0, std::hypot(hitch.x - axle.x, hitch.z - axle.z));
        trailer.middle = {hitch.x - trailer.along_x * to_middle, lerp(hitch.y, axle.y, std::min(1.0, part)), hitch.z - trailer.along_z * to_middle};
        out.trailer = trailer;
    }
    return out;
}

void Traffic::index_lanes() {
    on_lane_.clear();
    for (std::size_t i = 0; i < vehicles_.size(); ++i) {
        const Vehicle& v = vehicles_[i];
        double front = v.front;
        double left = kind(v).whole_length();
        for (std::size_t n = v.lanes.size(); n-- > 0;) {
            const Lane& l = lane(v.lanes[n]);
            on_lane_[v.lanes[n]].push_back({front, front - left, i});
            // Whoever shares the road with a track sees the tram, and the tram sees them, as if on the same lane.
            for (const SharedStretch& s : network_.tracks().shared(v.lanes[n])) {
                if (front > s.from - kComingTogether && front - left < s.to) {
                    on_lane_[s.other].push_back({front + s.shift, front - left + s.shift, i, s.from + s.shift});
                }
            }
            left -= front - l.begin;
            if (n > 0) {
                front = lane(v.lanes[n - 1]).end;
            }
        }
    }
    for (auto& [id, taken] : on_lane_) {
        std::ranges::sort(taken, {}, &Taken::rear);
    }
}

int Traffic::choose_turn(const Vehicle& v) {
    const Lane& l = lane(v.lanes.back());
    if (l.is_turn() || l.turns.empty()) {
        return -1;
    }
    const VehicleKind& k = kind(v);
    const double wheelbase = k.trailer_looks.empty() ? k.wheelbase : k.trailer_length * 0.8;
    double total = 0;
    int gentlest = l.turns.front();
    std::vector<std::pair<int, double>> choices;
    for (const int id : l.turns) {
        const Lane& turn = lane(id);
        const Lane& next = lane(turn.to);
        const Lane& best = lane(lane(gentlest).to);
        // Rather a road that is not meant for it than one that ends.
        const auto worth = [&](const Lane& road) { return (road.leads_nowhere ? 0 : 2) + (k.uses(road.way) ? 1 : 0); };
        const bool allowed = worth(next) == 3;
        if (worth(next) != worth(best) ? worth(next) > worth(best) : turn.radius > lane(gentlest).radius) {
            gentlest = id;
        }
        if (turn.radius < wheelbase * 1.5 || turn.bend > kSharpestWay || !allowed) {
            continue;
        }
        double weight = turn.bend < 30 ? 3 : 1;  // most drive straight on
        for (const auto& [closure, closed] : closures_) {
            weight = closed.lane == turn.to ? 0.05 : weight;
        }
        total += weight;
        choices.emplace_back(id, weight);
    }
    if (v.goal && !choices.empty()) {
        return std::ranges::min_element(choices, {}, [&](const auto& choice) {
            const Lane& next = lane(lane(choice.first).to);
            const Spot end = next.path.at(next.end).at;
            return std::hypot(end.x - v.goal->x, end.z - v.goal->z);
        })->first;
    }
    double pick = rng_.unit() * total;
    for (const auto& [id, weight] : choices) {
        pick -= weight;
        if (pick < 0) {
            return id;
        }
    }
    return choices.empty() ? gentlest : choices.back().first;
}

std::optional<std::size_t> Traffic::place(int lane_id, double front, int kind_id, ThingId id) {
    const VehicleKind& k = fleet_.kinds[static_cast<std::size_t>(kind_id)];
    const Lane& l = lane(lane_id);
    const double length = k.whole_length();
    // The end of a lane belongs to those already waiting there, and its start to those coming in.
    if (l.is_turn() || l.leads_nowhere || front > l.end || front - length < l.begin + 4) {
        return std::nullopt;
    }
    // Not in the middle of a crossing, nor where a track cuts across.
    const auto touches = [&](const auto& from, const auto& to) { return from < front + 2 && to > front - length - 2; };
    if (std::ranges::any_of(network_.tracks().crossings(lane_id), [&](const TrackCrossing& c) { return touches(c.from, c.to); }) ||
        std::ranges::any_of(network_.tracks().cuts(lane_id), [&](const auto& cut) { return touches(cut.first, cut.second); })) {
        return std::nullopt;
    }
    index_lanes();
    const bool past_the_platform = l.turns_back >= 0 && (l.stops.empty() || front > l.stops.back());
    if (past_the_platform || !platform_is_free(lane_id, 0)) {
        return std::nullopt;
    }
    const double room = 6 + l.limit_at(front) * 1.6;
    if (const auto found = on_lane_.find(lane_id); found != on_lane_.end()) {
        for (const Taken& other : found->second) {
            if (other.rear < front + room && other.front > front - length - room) {
                return std::nullopt;
            }
        }
    }
    Vehicle v;
    v.id = id;
    v.kind = kind_id;
    v.look = k.looks.empty() ? 0 : rng_.of(k.looks);
    v.trailer_look = k.trailer_looks.empty() ? 0 : rng_.of(k.trailer_looks);
    for (const Crew& member : k.crew) {
        v.crew_types.push_back(rng_.pick(0, static_cast<int>(member.types.size()) - 1));
    }
    v.lanes = {lane_id};
    v.front = front;
    v.eagerness = rng_.range(0.85, 1.05);
    v.next_turn = choose_turn(v);
    v.speed = std::min({k.top_speed, static_cast<double>(l.limit_at(front)) * 0.8, stopping_speed(l.end - front - 1)});
    for (const TrackCrossing& c : network_.tracks().crossings(lane_id)) {
        if (c.from > front) {
            v.speed = std::min(v.speed, stopping_speed(c.from - front - 2));
        }
    }
    v.next_stop = static_cast<std::size_t>(std::ranges::count_if(l.stops, [&](double stop) { return stop < front; }));
    if (network_.is_real() && !is_clear_of_people(v)) {
        return std::nullopt;
    }
    vehicles_.push_back(std::move(v));
    return vehicles_.size() - 1;
}

// Nobody is where it is, nor so close before it that it could not stop for them.
bool Traffic::is_clear_of_people(const Vehicle& v) const {
    constexpr double kSize = 0.4, kBesideACrossing = 1.5, kBesideAPath = 0.2;
    const Bodies its = bodies(v);
    const double reach = kind(v).whole_length() + kBesideACrossing + 1;
    for (const auto& [cell, there] : obstacles_) {
        for (const Obstacle& o : there) {
            if (std::hypot(o.at.x - its.vehicle.middle.x, o.at.z - its.vehicle.middle.z) > reach) {
                continue;
            }
            const Body somebody{o.at, o.along_x, o.along_z, 0, kSize, kSize};
            // Who crosses is on the move, and may be a step farther by the time it sets off.
            const double margin = o.crosses ? kBesideACrossing : kBesideAPath;
            if (touch(its.vehicle, somebody, margin) || (its.trailer && touch(*its.trailer, somebody, margin))) {
                return false;
            }
        }
    }
    const double to_stop = v.speed * v.speed / (2 * kBrake) + 2;
    return clear_of_obstacles(v, to_stop + 1) > to_stop && clear_of_people_crossing(v, to_stop + 1) > to_stop;
}

void Traffic::remove(std::size_t index) {
    const ThingId id = vehicles_[index].id;
    for (auto& [junction, inside] : crossing_) {
        std::erase(inside, id);
    }
    for (auto* list : {&granted_, &asking_}) {
        for (auto& [key, trams] : *list) {
            std::erase_if(trams, [&](const Grant& g) { return g.tram == id; });
        }
    }
    vehicles_.erase(vehicles_.begin() + static_cast<std::ptrdiff_t>(index));
}

// Asks for the junction ahead. Whoever has it can cross without stopping for another vehicle.
bool Traffic::try_to_cross(Vehicle& v, double time) {
    if (is_tram(v) && !platform_is_free(lane(v.next_turn).to, v.id)) {
        for (const int other : lane(v.lanes.back()).turns) {
            if (lane(lane(other).to).turns_back >= 0 && platform_is_free(lane(other).to, v.id)) {
                v.next_turn = other;
            }
        }
        if (!platform_is_free(lane(v.next_turn).to, v.id)) {
            return false;
        }
    }
    const Lane& turn = lane(v.next_turn);
    const Junction& junction = network_.junctions()[static_cast<std::size_t>(turn.junction)];
    if (junction.flows) {
        v.may_cross = true;
        return true;
    }
    if (!v.urgent && junction.signals && turn.north_south >= 0 && lamp_for(junction.phase(time), turn.north_south == 1) != Lamp::green) {
        return false;
    }
    // One after the other: whoever had the junction to itself while somebody ahead still waits for it would wait for ever.
    if (!v.urgent) {
        if (const auto queue = on_lane_.find(turn.from); queue != on_lane_.end()) {
            for (const Taken& other : queue->second) {
                const Vehicle& ahead = vehicles_[other.vehicle];
                if (ahead.id != v.id && !ahead.gives_way && ahead.lanes.back() == turn.from && ahead.front > v.front && !ahead.may_cross) {
                    return false;
                }
            }
        }
    }
    std::vector<ThingId>& inside = crossing_[turn.junction];
    if (tram_comes(turn.junction, v.next_turn, v)) {
        return false;
    }
    if (turn.bend > kSharpestWay && !inside.empty()) {
        return false;  // it swings out over the whole road
    }
    const VehicleKind& k = kind(v);
    const auto conflict = [&](int its_turn, bool is_long) {
        const auto [known, is_new] = conflicts_.try_emplace({v.next_turn, its_turn, is_long});
        if (is_new) {
            known->second = network_.in_conflict(v.next_turn, its_turn, is_long);
        }
        return known->second;
    };
    // The turn on which another vehicle is, or soon will be, in this junction.
    const auto turn_of = [&](const Vehicle& other, int at_junction) {
        for (const int id : other.lanes) {
            if (lane(id).is_turn() && lane(id).junction == at_junction) {
                return id;
            }
        }
        return other.next_turn;
    };
    // Whoever has blue lights goes first, and has the junction to itself: it crosses beside the middle of its lane, where
    // the ways of others that are clear of its turn may not be clear of it.
    if (!v.urgent) {
        for (const Vehicle& other : vehicles_) {
            if (other.urgent && other.next_turn >= 0 && lane(other.next_turn).junction == turn.junction && !lane(other.lanes.back()).is_turn() &&
                lane(other.lanes.back()).end - other.front < kHeard && other.next_turn != v.next_turn) {
                return false;
            }
        }
    }
    // Give way to those who are about to arrive on the main road, or come the other way.
    if (!v.urgent && turn.rank > 0 && v.patience < kUnfairWait) {
        for (const Vehicle& other : vehicles_) {
            if (other.next_turn < 0 || lane(other.next_turn).junction != turn.junction || lane(other.next_turn).rank >= turn.rank || lane(other.lanes.back()).is_turn()) {
                continue;
            }
            const Lane& its = lane(other.next_turn);
            const bool waits = junction.signals && its.north_south >= 0 && lamp_for(junction.phase(time), its.north_south == 1) != Lamp::green;
            constexpr double kAheadOfIt = 4;  // seconds
            if (!waits && other.speed > 0.5 && lane(other.lanes.back()).end - other.front < other.speed * kAheadOfIt + 4 && conflict(other.next_turn, k.is_long())) {
                return false;
            }
        }
    }
    double needed = k.whole_length() + kGap + 1;
    for (const ThingId id : inside) {
        const auto other = std::ranges::find(vehicles_, id, &Vehicle::id);
        if (other == vehicles_.end() || id == v.id) {  // its own tail may still be in here
            continue;
        }
        const int its_turn = turn_of(*other, turn.junction);
        if (its_turn >= 0 && lane(its_turn).to == turn.from) {
            continue;  // it comes behind
        }
        const bool is_long = k.is_long() || kind(*other).is_long() || !k.trailer_looks.empty() || !kind(*other).trailer_looks.empty();
        const bool alone = (v.urgent || other->urgent) && lane(its_turn).from != turn.from;
        if (alone || conflict(its_turn, is_long)) {
            return false;
        }
        if (its_turn == v.next_turn) {
            needed += kind(*other).whole_length() + kGap;
        }
    }
    for (const int beside : junction.near) {
        for (const ThingId id : crossing_[beside]) {
            const auto other = std::ranges::find(vehicles_, id, &Vehicle::id);
            if (other == vehicles_.end() || id == v.id) {
                continue;
            }
            const int its_turn = turn_of(*other, beside);
            if (its_turn < 0 || lane(its_turn).junction != beside || lane(its_turn).to == turn.from || lane(its_turn).from == turn.to) {
                continue;
            }
            if (conflict(its_turn, false)) {
                return false;
            }
        }
    }
    // There must be room for all of it on the other side, so that nobody has to stop in the middle.
    if (const auto beyond = on_lane_.find(turn.to); beyond != on_lane_.end()) {
        for (const Taken& other : beyond->second) {
            if (v.urgent && vehicles_[other.vehicle].gives_way && corridor(lane(turn.to))) {
                continue;
            }
            if (other.rear < lane(turn.to).begin + needed && other.front > lane(turn.to).begin && lane(vehicles_[other.vehicle].lanes.front()).junction != turn.junction) {
                return false;
            }
        }
    }
    // Where no signals see to it, those who have waited long get their turn.
    if (!junction.signals && v.patience < kFairWait) {
        for (const Vehicle& other : vehicles_) {
            if (other.patience > kFairWait && other.patience < kUnfairWait && !other.may_cross && other.next_turn >= 0 && lane(other.next_turn).junction == turn.junction &&
                lane(other.lanes.back()).end - other.front < 1 && other.lanes.back() != v.lanes.back() && conflict(other.next_turn, true)) {
                return false;
            }
        }
    }
    inside.push_back(v.id);
    v.may_cross = true;
    return true;
}

// Distance from the front bumper to the next vehicle on the way it will take.
double Traffic::free_way(const Vehicle& v, std::size_t self, double horizon) const {
    double from = v.front, travelled = 0;
    int id = v.lanes.back();
    int turn = v.next_turn;
    while (travelled < horizon) {
        const Lane& l = lane(id);
        double nearest = kLoss;
        if (const auto found = on_lane_.find(id); found != on_lane_.end()) {
            for (const Taken& other : found->second) {
                if (other.vehicle != self && other.front > from + 1e-6) {
                    nearest = std::min(nearest, std::max(other.rear, other.not_before) - from);
                }
            }
        }
        if (nearest < kLoss) {
            return travelled + nearest;
        }
        travelled += l.end - from;
        if (l.is_turn()) {
            id = l.to;
            turn = -1;  // it has not chosen that far ahead
        } else if (turn >= 0) {
            id = turn;
        } else {
            break;
        }
        from = lane(id).begin;
    }
    return kLoss;
}

// How far it may drive before some part of it would touch somebody on a crossing. In a bend a body lies farther to the side
// than the lane, and its tail cuts the corner, so whoever stands beside the lane may still be in its way.
double Traffic::clear_of_people_crossing(const Vehicle& v, double horizon) const {
    constexpr double kEvery = 0.4, kFarthest = 16, kSize = 0.4, kMargin = 0.12, kBeside = 5;
    const Bodies now = bodies(v);
    const double reach = std::min(horizon, kFarthest);
    struct Person {
        Body body;
        double margin;
    };
    std::vector<Person> people;
    const double around = kind(v).whole_length() + reach + kBeside;
    const auto [x0, z0] = cell_of(now.vehicle.middle.x - around, now.vehicle.middle.z - around);
    const auto [x1, z1] = cell_of(now.vehicle.middle.x + around, now.vehicle.middle.z + around);
    const auto touches = [&](const Bodies& its, const Body& person, double margin) { return touch(its.vehicle, person, margin) || (its.trailer && touch(*its.trailer, person, margin)); };
    for (int x = x0; x <= x1; ++x) {
        for (auto it = obstacles_.lower_bound({x, z0}); it != obstacles_.end() && it->first <= std::pair(x, z1); ++it) {
            for (const Obstacle& o : it->second) {
                const Body person{o.at, o.along_x, o.along_z, 0, kSize, kSize};
                // Whom it touches already it can only leave behind.
                if (o.crosses && !touches(now, person, 0)) {
                    // Beside whoever stands so close already it drives on, as long as it comes no closer than that.
                    people.push_back({person, touches(now, person, kMargin) ? 0 : kMargin});
                }
            }
        }
    }
    if (people.empty()) {
        return kLoss;
    }
    Vehicle later = v;
    for (double d = kEvery; d < reach; d += kEvery) {
        later.front += kEvery;
        while (later.front > lane(later.lanes.back()).end) {
            const Lane& l = lane(later.lanes.back());
            const int next = l.is_turn() ? l.to : later.next_turn;
            if (next < 0 || (l.is_turn() && later.lanes.size() > v.lanes.size() + 1)) {
                return kLoss;  // where it goes from there is not decided yet
            }
            later.front = lane(next).begin + later.front - l.end;
            later.lanes.push_back(next);
        }
        const Bodies its = bodies(later);
        if (std::ranges::any_of(people, [&](const Person& person) { return touches(its, person.body, person.margin); })) {
            return d - kEvery;
        }
    }
    return kLoss;
}

double Traffic::clear_of_obstacles(const Vehicle& v, double horizon) const {
    if (obstacles_.empty()) {
        return kLoss;
    }
    // On the real map a path may lie right beside the lane, so there the whole person counts and not only their middle.
    const double half = kind(v).width / 2 + (network_.is_real() ? 0.45 : 0.2);
    double s = v.front;
    int id = v.lanes.back();
    for (double d = 0.5; d < horizon; d += 1) {
        double at = s + d;
        // Step onto the following lanes as the way leads there.
        while (at > lane(id).end) {
            const Lane& l = lane(id);
            const int next = l.is_turn() ? l.to : id == v.lanes.back() ? v.next_turn : -1;
            if (next < 0) {
                return kLoss;
            }
            const double over = at - l.end;
            id = next;
            at = lane(id).begin + over;
            s = at - d;
        }
        const Pose pose = lane(id).path.at(at);
        const auto [cx, cz] = cell_of(pose.at.x, pose.at.z);
        for (int i = -1; i <= 1; ++i) {
            for (int k = -1; k <= 1; ++k) {
                const auto found = obstacles_.find({cx + i, cz + k});
                if (found == obstacles_.end()) {
                    continue;
                }
                for (const Obstacle& o : found->second) {
                    const double ox = o.at.x - pose.at.x, oz = o.at.z - pose.at.z;
                    const double ahead = ox * pose.along_x + oz * pose.along_z, side = std::abs(-ox * pose.along_z + oz * pose.along_x);
                    if (std::abs(ahead) <= 0.6 && side < half + o.moves && std::abs(o.at.y - pose.at.y) < 2.5) {
                        return d + ahead;
                    }
                }
            }
        }
    }
    return kLoss;
}

void Traffic::drive(std::size_t index, double time, double seconds) {
    Vehicle& v = vehicles_[index];
    const VehicleKind& k = kind(v);
    const Lane& l = lane(v.lanes.back());
    if (v.next_turn < 0) {
        v.next_turn = choose_turn(v);  // the road may have been joined to others since
    }
    const double horizon = v.speed * v.speed / (2 * kBrake) + v.speed * 1.5 + 8;

    // The speed that the road allows, here and in the bends ahead.
    const double haste = v.urgent ? kUrgentHaste : v.eagerness;
    double wanted = std::min(k.top_speed, l.limit_at(v.front) * haste);
    double d = 2;
    for (double s = v.front + 2; s < l.end && d < horizon; s += 2, d += 2) {
        wanted = std::min(wanted, std::sqrt(std::pow(l.limit_at(s) * haste, 2) + 2 * kBrake * d));
    }
    const double to_end = l.end - v.front;
    const int next = l.is_turn() ? l.to : v.next_turn;
    if (next >= 0 && to_end < horizon) {
        const Lane& after = lane(next);
        for (double s = 0; s < after.end - after.begin && to_end + s < horizon; s += 2) {
            wanted = std::min(wanted, std::sqrt(std::pow(after.limit_at(after.begin + s) * haste, 2) + 2 * kBrake * (to_end + s)));
        }
    }

    // Between the lanes it passes beside those who have pulled over; elsewhere it stays behind the one in front.
    const bool between = std::abs(v.aside) > 0.3 && !l.is_turn() && !v.gives_way;
    double room = (between ? clear_ahead(v, index, horizon + 20) : free_way(v, index, horizon + 20)) - kGap;
    // Whoever is in a closed piece that goes on in the next lane drives on through it.
    const bool shut_in = std::ranges::any_of(closures_, [&](const auto& c) { return c.second.lane == v.lanes.back() && v.front >= c.second.from; });
    for (const auto& [id, closed] : closures_) {
        if (closed.lane == v.lanes.back() && v.front < closed.from) {
            room = std::min(room, closed.from - v.front - 0.5);
        } else if (closed.lane == next && !(shut_in && closed.from < lane(next).begin + 1)) {
            room = std::min(room, to_end + closed.from - lane(next).begin - 0.5);
        }
    }
    const double to_people = std::min(clear_of_obstacles(v, std::min(horizon, 24.0)) - kObstacleRoom, clear_of_people_crossing(v, horizon));
    if (v.urgent && !l.is_turn()) {
        // Whoever is on the way out of the junction cannot pull over before all of it is in the street.
        for (const ThingId id : l.junction >= 0 ? crossing_[l.junction] : std::vector<ThingId>{}) {
            const Vehicle* other = find(id);
            if (other == nullptr || other == &v) {
                continue;
            }
            const auto turn = std::ranges::find_if(other->lanes, [&](int its) { return lane(its).is_turn() && lane(its).junction == l.junction; });
            if (comes_out_beside(turn != other->lanes.end() ? *turn : other->next_turn, v)) {
                room = std::min(room, to_end - kRoomToComeOut);
            }
        }
    }
    if (is_tram(v)) {
        room = std::min({room, way_for_a_tram(v, index, time, horizon), way_to_stop(v, seconds)});
    } else {
        room = std::min(room, clear_of_tracks(v));
    }
    if (!l.is_turn()) {
        // Decide in time to stop in front of the junction.
        const double back = v.next_turn >= 0 && lane(v.next_turn).bend > kSharpestWay ? kTurningBack : 0;
        if (!v.may_cross && to_end - back < v.speed * v.speed / (2 * kBrake) + v.speed * 2 * seconds + 3 && v.next_turn >= 0) {
            try_to_cross(v, time);
        }
        if (!v.may_cross) {
            room = std::min(room, to_end - back - 0.2);
        }
    }
    constexpr double kSetsOff = 1;  // with this much room it would drive
    v.for_people = v.speed < 0.1 && to_people < kSetsOff && room > kSetsOff ? v.for_people + seconds : 0;
    room = std::max(0.0, std::min(room, to_people));
    wanted = std::min({wanted, stopping_speed(room), room / kHeadway + 0.5});
    if (v.held || (v.gives_way && !l.is_turn())) {
        wanted = std::min(wanted, std::max(0.0, v.speed - kBrake * seconds));  // gently, wherever that is
    }
    v.speed = std::min({wanted, v.speed + kSpeedUp * seconds, room / seconds});
    v.speed = std::max(0.0, v.speed);
    v.patience = v.speed < 0.1 && v.stood <= 0 ? v.patience + seconds : 0;
    v.front += v.speed * seconds;

    // On to the next lane, and off the last ones.
    while (v.front > lane(v.lanes.back()).end) {
        const Lane& done = lane(v.lanes.back());
        const int onto = done.is_turn() ? done.to : v.next_turn;
        const double over = v.front - done.end;
        v.lanes.push_back(onto);
        v.front = lane(onto).begin + over;
        v.next_stop = 0;
        v.stood = 0;
        if (!lane(onto).is_turn()) {
            v.next_turn = choose_turn(v);
            v.may_cross = false;
        }
    }
    double covered = v.front - lane(v.lanes.back()).begin;
    std::size_t needed = 1;
    while (needed < v.lanes.size() && covered < k.whole_length()) {
        const Lane& earlier = lane(v.lanes[v.lanes.size() - 1 - needed]);
        covered += earlier.end - earlier.begin;
        ++needed;
    }
    while (v.lanes.size() > needed) {
        const Lane& left = lane(v.lanes.front());
        v.lanes.pop_front();
        if (left.is_turn()) {
            const auto in_there = [&](int id) { return id >= 0 && lane(id).is_turn() && lane(id).junction == left.junction; };
            if (std::ranges::none_of(v.lanes, in_there) && !(v.may_cross && in_there(v.next_turn))) {
                std::erase(crossing_[left.junction], v.id);
            }
        }
    }
    if (is_tram(v)) {
        leave_crossings(v);
    }
}

// On a road with one lane each way an urgent vehicle takes the middle, where those who turn into the other lane would meet it.
bool Traffic::comes_out_beside(int turn, const Vehicle& urgent) const {
    const Lane& its = lane(urgent.lanes.back());
    if (turn < 0 || !lane(turn).is_turn() || its.is_turn() || (its.way != Way::street && its.way != Way::paved)) {
        return false;
    }
    const Lane& onto = lane(lane(turn).to);
    const Spot out = onto.path.at(onto.begin).at, end = its.path.at(its.end).at;
    constexpr double kSameRoad = 6;
    return std::hypot(out.x - end.x, out.z - end.z) < kSameRoad;
}

// Who hears a siren and pulls over.
void Traffic::make_way() {
    for (Vehicle& v : vehicles_) {
        v.gives_way = false;
    }
    for (const Vehicle& urgent : vehicles_) {
        if (!urgent.urgent || !corridor(lane(urgent.lanes.back()))) {
            continue;
        }
        const Body siren = bodies(urgent).vehicle;
        for (Vehicle& v : vehicles_) {
            if (v.urgent || lane(v.lanes.back()).is_turn() || v.lanes.size() > 1 || !corridor(lane(v.lanes.back()))) {
                continue;  // it clears the junction first
            }
            const Body body = bodies(v).vehicle;
            const double ox = body.middle.x - siren.middle.x, oz = body.middle.z - siren.middle.z;
            const double ahead = ox * siren.along_x + oz * siren.along_z, side = std::abs(ox * siren.along_z - oz * siren.along_x);
            const bool same_road = std::abs(siren.along_x * body.along_x + siren.along_z * body.along_z) > 0.8 && side < 14;
            const bool ahead_of_it = ahead > -(kPassed + kind(v).whole_length() / 2) && ahead < kHeard;
            if (std::abs(body.middle.y - siren.middle.y) < 4 && same_road && ahead_of_it) {
                v.gives_way = true;
            }
        }
    }
}

// Moves it sideways, unless that would touch somebody.
void Traffic::steer_aside(std::size_t index, double seconds) {
    Vehicle& v = vehicles_[index];
    const Lane& l = lane(v.lanes.back());
    double wanted = 0;
    if (v.urgent) {
        // Across a junction it keeps to where it came from.
        wanted = l.is_turn() ? v.aside : corridor(l).value_or(0);
    } else if (v.gives_way) {
        wanted = (l.way == Way::boulevard || l.way == Way::freeway) && l.number == 0 ? -kPullOver : kPullOver;
    }
    if (std::abs(v.aside - wanted) < 1e-9 || (v.speed < 0.2 && !v.gives_way && !v.urgent)) {
        return;
    }
    const double before = v.aside;
    v.aside += std::clamp(wanted - v.aside, -kDrift * seconds, kDrift * seconds);
    const Bodies mine = bodies(v);
    for (std::size_t i = 0; i < vehicles_.size(); ++i) {
        if (i == index) {
            continue;
        }
        const Bodies other = bodies(vehicles_[i]);
        if (std::hypot(other.vehicle.middle.x - mine.vehicle.middle.x, other.vehicle.middle.z - mine.vehicle.middle.z) > 40) {
            continue;
        }
        constexpr double kMargin = 0.05;
        if (touch(mine.vehicle, other.vehicle, kMargin) || (other.trailer && touch(mine.vehicle, *other.trailer, kMargin)) || (mine.trailer && touch(*mine.trailer, other.vehicle, kMargin))) {
            v.aside = before;
            return;
        }
    }
}

// The same as free_way for one that drives between the lanes: whoever is really in front of it counts.
double Traffic::clear_ahead(const Vehicle& v, std::size_t self, double horizon) const {
    const Body me = bodies(v).vehicle;
    double nearest = kLoss;
    for (std::size_t i = 0; i < vehicles_.size(); ++i) {
        if (i == self) {
            continue;
        }
        const Bodies theirs = bodies(vehicles_[i]);
        for (const Body* body : {&theirs.vehicle, theirs.trailer ? &*theirs.trailer : nullptr}) {
            if (body == nullptr || std::abs(body->middle.y - me.middle.y) > 4) {
                continue;
            }
            const double ox = body->middle.x - me.middle.x, oz = body->middle.z - me.middle.z;
            const double ahead = ox * me.along_x + oz * me.along_z, side = std::abs(oz * me.along_x - ox * me.along_z);
            const double cos = std::abs(body->along_x * me.along_x + body->along_z * me.along_z), sin = std::abs(body->along_x * me.along_z - body->along_z * me.along_x);
            const double half_length = (body->length * cos + body->width * sin) / 2, half_width = (body->width * cos + body->length * sin) / 2;
            constexpr double kBeside = 0.12;
            if (ahead > 0 && ahead < horizon + 20 && side < half_width + me.width / 2 + kBeside) {
                nearest = std::min(nearest, ahead - half_length - me.length / 2);
            }
        }
    }
    return nearest;
}

const Vehicle* Traffic::find(ThingId id) const {
    const auto found = std::ranges::find(vehicles_, id, &Vehicle::id);
    return found == vehicles_.end() ? nullptr : &*found;
}

void Traffic::set_urgent(ThingId id, bool urgent) {
    if (const auto v = std::ranges::find(vehicles_, id, &Vehicle::id); v != vehicles_.end()) {
        v->urgent = urgent;
    }
}

void Traffic::hold(ThingId id, bool held) {
    if (const auto v = std::ranges::find(vehicles_, id, &Vehicle::id); v != vehicles_.end()) {
        v->held = held;
    }
}

void Traffic::send_to(ThingId id, std::optional<Spot> place) {
    if (const auto v = std::ranges::find(vehicles_, id, &Vehicle::id); v != vehicles_.end()) {
        v->goal = place;
        if (!v->may_cross && !lane(v->lanes.back()).is_turn()) {
            v->next_turn = choose_turn(*v);
        }
    }
}

int Traffic::close_lane(int closed, double from, double to) {
    closures_[next_closure_] = {closed, from, to};
    return next_closure_++;
}

void Traffic::reopen(int closure) { closures_.erase(closure); }

void Traffic::step(double time, double seconds, const std::vector<Obstacle>& obstacles) {
    obstacles_.clear();
    for (const Obstacle& o : obstacles) {
        obstacles_[cell_of(o.at.x, o.at.z)].push_back(o);
    }
    make_way();
    for (std::size_t i = 0; i < vehicles_.size(); ++i) {
        index_lanes();
        steer_aside(i, seconds);
        drive(i, time, seconds);
    }
}

bool Traffic::someone_drives_near(const Spot& at, double reach) const {
    return std::ranges::any_of(vehicles_, [&](const Vehicle& v) {
        if (v.speed < 0.3) {
            return false;
        }
        const Body body = bodies(v).vehicle;
        return std::hypot(body.middle.x - at.x, body.middle.z - at.z) < reach + body.length / 2;
    });
}

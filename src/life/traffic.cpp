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
constexpr double kSwerve = 0.4;        // blocks aside for each block driven
constexpr double kMakeWay = 48;        // blocks ahead of blue lights that others notice them
constexpr double kBesideTheWay = 6.4;  // the lane beside theirs counts, a boulevard's other half does not
constexpr double kMostAside = 2.5;     // enough to let another pass
constexpr double kGivesUp = 10;        // seconds an urgent vehicle may be stuck before the others move on again
constexpr double kOwnTurn = 11;        // seconds before those on the other side of a closure may go
constexpr double kCreep = 0.3;         // blocks a second that a stuck urgent vehicle works itself sideways
constexpr double kFairWait = 12, kUnfairWait = 45;  // seconds; whoever waited this long goes before the others

std::pair<int, int> cell_of(double x, double z) { return {static_cast<int>(std::floor(x / kCell)), static_cast<int>(std::floor(z / kCell))}; }

// The speed from which it can still stop within this distance.
double stopping_speed(double distance) { return distance <= 0 ? 0 : std::sqrt(2 * kBrake * distance); }

// So far from the middle of a lane towards the kerb.
Spot beside(const Pose& pose, double aside) { return {pose.at.x - pose.along_z * aside * kKerbSide, pose.at.y, pose.at.z + pose.along_x * aside * kKerbSide}; }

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

Traffic::Traffic(const Network& network, const Fleet& fleet, std::uint64_t seed) : network_(network), fleet_(fleet), rng_(stream_seed(seed, "traffic")) {}

// A place this far behind the vehicle's front, back along the lanes it came by.
Pose Traffic::behind(const Vehicle& v, double distance) const {
    double s = v.front - distance;
    // Every part passes where the front has been.
    double aside = v.aside;
    if (!v.drift.empty()) {
        const double there = v.driven - distance;
        aside = there <= v.drift.front().first ? v.drift.front().second : v.aside;
        for (std::size_t i = v.drift.size(); i-- > 1;) {
            const auto& [before, was] = v.drift[i - 1];
            const auto& [after, is] = v.drift[i];
            if (there >= before) {
                aside = lerp(was, is, clamp01((there - before) / std::max(1e-9, after - before)));
                break;
            }
        }
    }
    for (std::size_t i = v.lanes.size(); i-- > 0;) {
        const Lane& l = lane(v.lanes[i]);
        if (s >= l.begin || i == 0) {
            Pose pose = l.path.at(s);
            pose.at = beside(pose, aside);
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

int Traffic::choose_turn(Vehicle& v) {
    const Lane& l = lane(v.lanes.back());
    if (l.is_turn() || l.turns.empty()) {
        return -1;
    }
    if (!v.errand.empty()) {
        const int told = v.errand.front();
        if (std::ranges::contains(l.turns, told)) {
            v.errand.pop_front();
            return told;
        }
        v.errand.clear();
    }
    const VehicleKind& k = kind(v);
    const double wheelbase = k.trailer_looks.empty() ? k.wheelbase : k.trailer_length * 0.8;
    double total = 0;
    int gentlest = l.turns.front();
    std::vector<std::pair<int, double>> choices;
    for (const int id : l.turns) {
        const Lane& turn = lane(id);
        const Lane& next = lane(turn.to);
        const bool allowed = k.uses(next.way), had = k.uses(lane(lane(gentlest).to).way);
        if (allowed != had ? allowed : turn.radius > lane(gentlest).radius) {
            gentlest = id;
        }
        if (turn.radius < wheelbase * 1.5 || turn.bend > kSharpestWay || !k.uses(next.way)) {
            continue;
        }
        double weight = turn.bend < 30 ? 3 : 1;  // most drive straight on
        for (const auto& [id_of_block, block] : blocks_) {
            weight = block.lane == turn.to ? 0.05 : weight;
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
    if (l.is_turn() || front > l.end || front - length < l.begin + 4) {
        return std::nullopt;
    }
    index_lanes();
    for (const Closure& c : closures_) {
        for (int side = 0; side < 2; ++side) {
            if ((side == 0 ? c.lane : c.other) == lane_id && front > c.zone[side][0] - 8 && front - length < c.zone[side][1] + 2) {
                return std::nullopt;
            }
        }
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
    vehicles_.push_back(std::move(v));
    return vehicles_.size() - 1;
}

void Traffic::remove(std::size_t index) {
    const ThingId id = vehicles_[index].id;
    for (auto& [junction, inside] : crossing_) {
        std::erase(inside, id);
    }
    for (Closure& c : closures_) {
        std::erase(c.inside, id);
        std::erase(c.working, id);
    }
    vehicles_.erase(vehicles_.begin() + static_cast<std::ptrdiff_t>(index));
}

// Asks for the junction ahead. Whoever has it can cross without stopping for another vehicle.
bool Traffic::try_to_cross(Vehicle& v, double time) {
    const Lane& turn = lane(v.next_turn);
    const Junction& junction = network_.junctions()[static_cast<std::size_t>(turn.junction)];
    if (!v.urgent && std::ranges::any_of(rushes_, [&](const Rush& r) { return std::ranges::contains(r.junctions, turn.junction); })) {
        return false;
    }
    if (!v.urgent && junction.signals && turn.north_south >= 0 && lamp_for(junction.phase(time), turn.north_south == 1) != Lamp::green) {
        return false;
    }
    std::vector<ThingId>& inside = crossing_[turn.junction];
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
    const auto turn_of = [&](const Vehicle& other) {
        for (const int id : other.lanes) {
            if (lane(id).is_turn() && lane(id).junction == turn.junction) {
                return id;
            }
        }
        return other.next_turn;
    };
    double needed = k.whole_length() + kGap + 1;
    for (const ThingId id : inside) {
        const auto other = std::ranges::find(vehicles_, id, &Vehicle::id);
        if (other == vehicles_.end()) {
            continue;
        }
        const int its_turn = turn_of(*other);
        const bool is_long = k.is_long() || kind(*other).is_long() || !k.trailer_looks.empty() || !kind(*other).trailer_looks.empty();
        if (conflict(its_turn, is_long)) {
            return false;
        }
        if (its_turn == v.next_turn) {
            needed += kind(*other).whole_length() + kGap;
        }
    }
    // There must be room for all of it on the other side, so that nobody has to stop in the middle.
    if (const auto beyond = on_lane_.find(turn.to); beyond != on_lane_.end() && !v.urgent) {
        const double half = k.width / 2;
        for (const Taken& other : beyond->second) {
            if (Side{-half, half}.overlaps(side_of(vehicles_[other.vehicle])) && other.rear < lane(turn.to).begin + needed && other.front > lane(turn.to).begin && lane(vehicles_[other.vehicle].lanes.front()).junction != turn.junction) {
                return false;
            }
        }
    }
    // Where no signals see to it, those who have waited long get their turn.
    if (!junction.signals && !v.urgent && v.patience < kFairWait) {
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
    const double half = kind(v).width / 2;
    while (travelled < horizon) {
        const Lane& l = lane(id);
        double nearest = kLoss;
        if (const auto found = on_lane_.find(id); found != on_lane_.end()) {
            for (const Taken& other : found->second) {
                if (other.vehicle == self || other.front <= from + 1e-6) {
                    continue;
                }
                // Those that stand clear of the way it will take do not matter.
                const double there = aside_at(v, travelled + other.rear - from - kGap);
                const Side mine{std::min(there, v.goal_aside) - half, std::max(there, v.goal_aside) + half};
                if (mine.overlaps(side_of(vehicles_[other.vehicle]))) {
                    nearest = std::min(nearest, other.rear - from);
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

double Traffic::clear_of_obstacles(const Vehicle& v, double horizon) const {
    if (obstacles_.empty()) {
        return kLoss;
    }
    const double half = kind(v).width / 2 + 0.2;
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
        const double aside = aside_at(v, d);
        const auto [cx, cz] = cell_of(pose.at.x, pose.at.z);
        for (int i = -1; i <= 1; ++i) {
            for (int k = -1; k <= 1; ++k) {
                const auto found = obstacles_.find({cx + i, cz + k});
                if (found == obstacles_.end()) {
                    continue;
                }
                for (const Obstacle& o : found->second) {
                    const double ox = o.at.x - pose.at.x, oz = o.at.z - pose.at.z;
                    const double ahead = ox * pose.along_x + oz * pose.along_z, side = std::abs((-ox * pose.along_z + oz * pose.along_x) * kKerbSide - aside);
                    if (std::abs(ahead) <= 0.6 && side < half && std::abs(o.at.y - pose.at.y) < 2.5) {
                        return d + ahead;
                    }
                }
            }
        }
    }
    return kLoss;
}

// ---- Making way, closures and errands ----

const Vehicle* Traffic::find(ThingId id) const {
    const auto found = std::ranges::find(vehicles_, id, &Vehicle::id);
    return found == vehicles_.end() ? nullptr : &*found;
}

Vehicle* Traffic::seek(ThingId id) {
    const auto found = std::ranges::find(vehicles_, id, &Vehicle::id);
    return found == vehicles_.end() ? nullptr : &*found;
}

double Traffic::room_beside(int lane_id, double width) const {
    const Lane& l = lane(lane_id);
    const bool outer = l.number > 0;
    double verge = 0;  // from the lane's middle to where the asphalt ends
    switch (l.way) {
        case Way::street: verge = streets::edge(false) - streets::street_lanes[0]; break;
        case Way::boulevard: verge = outer ? streets::edge(true) - 0.3 - streets::boulevard_lanes[1] : 0; break;
        case Way::freeway: verge = outer ? country::freeway_edge - country::freeway_lanes[1] : 0; break;
        case Way::paved: verge = country::paved_edge - country::paved_lanes[0]; break;
        case Way::dirt: verge = country::dirt_edge - country::dirt_lanes[0]; break;
        case Way::old_town:
        case Way::sea: break;
    }
    return std::max(0.0, verge - width / 2);
}

bool Traffic::allowed(const VehicleKind& k, const Lane& turn) const {
    const double wheelbase = k.trailer_looks.empty() ? k.wheelbase : k.trailer_length * 0.8;
    return turn.radius >= wheelbase * 1.5 && turn.bend <= kSharpestWay && k.uses(lane(turn.to).way);
}

std::map<int, double> Traffic::ways_to(int goal, double at, int kind_id) const {
    const VehicleKind& k = fleet_.kinds[static_cast<std::size_t>(kind_id)];
    constexpr double kFarthest = 700;
    // Turns by the lane they lead onto.
    std::multimap<int, int> into;
    for (std::size_t id = 0; id < network_.lanes().size(); ++id) {
        const Lane& l = network_.lanes()[id];
        if (l.is_turn() && allowed(k, l)) {
            into.emplace(l.to, static_cast<int>(id));
        }
    }
    std::map<int, double> found;
    std::set<std::pair<double, int>> open{{at - lane(goal).begin, goal}};
    while (!open.empty()) {
        const auto [far, id] = *open.begin();
        open.erase(open.begin());
        if (far > kFarthest || !found.emplace(id, far).second) {
            continue;
        }
        for (auto [it, end] = into.equal_range(id); it != end; ++it) {
            const Lane& turn = lane(it->second);
            const Lane& before = lane(turn.from);
            if (!found.contains(turn.from)) {
                open.emplace(far + turn.end - turn.begin + before.end - before.begin, turn.from);
            }
        }
    }
    return found;
}

bool Traffic::send(ThingId id, const Halt& halt) {
    Vehicle* v = seek(id);
    if (v == nullptr) {
        return false;
    }
    int from = v->lanes.back();
    const bool crossing = lane(from).is_turn() || v->may_cross;
    if (lane(from).is_turn()) {
        from = lane(from).to;
    } else if (crossing) {
        from = lane(v->next_turn).to;
    }
    std::deque<int> errand;
    if (from != halt.lane || (!crossing && v->front > halt.at)) {
        const auto far = ways_to(halt.lane, halt.at, v->kind);
        // From here on along whatever brings it nearer. The first step may also lead away, if it has just passed its goal.
        const VehicleKind& k = kind(*v);
        constexpr std::size_t kMostTurns = 40;
        for (int at = from; at != halt.lane || errand.empty();) {
            int best = -1;
            double least = 1e9;
            for (const int turn : lane(at).turns) {
                const auto rest = far.find(lane(turn).to);
                if (rest != far.end() && allowed(k, lane(turn)) && rest->second + lane(turn).end < least) {
                    least = rest->second + lane(turn).end;
                    best = turn;
                }
            }
            if (best < 0 || errand.size() > kMostTurns) {
                return false;
            }
            errand.push_back(best);
            at = lane(best).to;
        }
    }
    v->errand = std::move(errand);
    v->halt = halt;
    v->standing = false;
    if (!crossing) {
        v->next_turn = choose_turn(*v);
    }
    return true;
}

void Traffic::let_go(ThingId id) {
    if (Vehicle* v = seek(id)) {
        v->halt.reset();
        v->standing = false;
        v->patience = 0;
        v->errand.clear();
        v->beside = 0;
    }
}

void Traffic::hurry(ThingId id, bool urgent, double pace) {
    if (Vehicle* v = seek(id)) {
        v->urgent = urgent;
        v->pace = pace;
    }
}

void Traffic::keep_beside(ThingId id, double aside) {
    if (Vehicle* v = seek(id)) {
        v->beside = aside;
    }
}

void Traffic::hold(ThingId id, bool held) {
    if (Vehicle* v = seek(id)) {
        v->held = held;
    }
}

void Traffic::send_to(ThingId id, std::optional<Spot> place) {
    if (Vehicle* v = seek(id)) {
        v->goal = place;
        if (!v->may_cross && !lane(v->lanes.back()).is_turn()) {
            v->next_turn = choose_turn(*v);
        }
    }
}

int Traffic::close_lane(int closed, double from, double to) {
    blocks_[next_number_] = {closed, from, to};
    return next_number_++;
}

void Traffic::reopen(int closure) { blocks_.erase(closure); }

std::optional<Closure> Traffic::plan_closure(int lane_id, double from, double to, double pass) const {
    const Lane& l = lane(lane_id);
    const bool wide = l.way == Way::boulevard || l.way == Way::freeway;
    if (l.is_turn() || (wide && l.number == 0) || l.way == Way::old_town || l.way == Way::dirt) {
        return std::nullopt;
    }
    Closure c;
    c.lane = lane_id;
    c.from = from;
    c.to = to;
    c.pass = pass;
    // Room to steer aside and back, and at both ends for one that waits.
    const double taper = std::abs(pass) / kSwerve + 2;
    constexpr double kWaiting = 7;
    c.zone[0][0] = from - taper;
    c.zone[0][1] = to + taper;
    if (c.zone[0][0] < l.begin + kWaiting || c.zone[0][1] > l.end - kWaiting) {
        return std::nullopt;
    }
    const double apart = l.way == Way::freeway     ? country::freeway_lanes[1] - country::freeway_lanes[0]
                         : l.way == Way::boulevard ? streets::boulevard_lanes[1] - streets::boulevard_lanes[0]
                         : l.way == Way::paved     ? 2 * country::paved_lanes[0]
                                                   : 2 * streets::street_lanes[0];
    const auto next_to = [&](double at) { return beside(l.path.at(at), -apart); };
    // The lane on which one passes: there, both ends of the closure lie on it.
    const Spot first = next_to(c.zone[0][0]), last = next_to(c.zone[0][1]);
    const auto nearest_on = [](const Path& path, const Spot& p) {
        std::pair<double, double> best{1e9, 0};  // how far away, and where
        for (std::size_t i = 0; i < path.points.size(); ++i) {
            best = std::min(best, {std::hypot(path.points[i].x - p.x, path.points[i].z - p.z) + std::abs(path.points[i].y - p.y), path.travelled[i]});
        }
        return best;
    };
    const RegionKey region = region_of(first.x, first.z);
    for (const Stretch& s : network_.stretches(region)) {
        if (s.lane == lane_id || s.lane == c.other || std::hypot(s.middle.x - first.x, s.middle.z - first.z) > 20) {
            continue;
        }
        const Lane& other = lane(s.lane);
        const auto [near_first, at_first] = nearest_on(other.path, first);
        const auto [near_last, at_last] = nearest_on(other.path, last);
        constexpr double kOnIt = 0.9;
        if (near_first < kOnIt && near_last < kOnIt && other.way == l.way && (at_last > at_first) == wide) {
            c.other = s.lane;
            c.zone[1][0] = std::min(at_first, at_last);
            c.zone[1][1] = std::max(at_first, at_last);
        }
    }
    if (c.other < 0 || c.zone[1][0] < lane(c.other).begin + kWaiting || c.zone[1][1] > lane(c.other).end - kWaiting) {
        return std::nullopt;
    }
    for (const Closure& known : closures_) {
        for (const int a : {known.lane, known.other}) {
            if (a == c.lane || a == c.other) {
                return std::nullopt;
            }
        }
    }
    return c;
}

std::optional<int> Traffic::close_lane(int lane_id, double from, double to, double pass, const std::vector<ThingId>& working) {
    const std::optional<Closure> plan = plan_closure(lane_id, from, to, pass);
    if (!plan) {
        return std::nullopt;
    }
    Closure c = *plan;
    c.id = next_number_++;
    c.working = working;
    // Whoever is there now goes on as before; the lane is closed when they have left.
    for (const Vehicle& v : vehicles_) {
        for (int side = 0; side < 2; ++side) {
            const auto front = front_on(v, side == 0 ? c.lane : c.other);
            if (front && *front > c.zone[side][0] && *front - kind(v).whole_length() < c.zone[side][1] && !std::ranges::contains(working, v.id)) {
                c.inside.push_back(v.id);
            }
        }
    }
    closures_.push_back(std::move(c));
    return closures_.back().id;
}

void Traffic::join_closure(int closure, ThingId vehicle) {
    if (const auto c = std::ranges::find(closures_, closure, &Closure::id); c != closures_.end()) {
        c->working.push_back(vehicle);
    }
}

bool Traffic::is_shut(int closure) const {
    const auto c = std::ranges::find(closures_, closure, &Closure::id);
    return c != closures_.end() && c->state == Closure::State::shut;
}

void Traffic::open_lane(int closure) {
    if (const auto c = std::ranges::find(closures_, closure, &Closure::id); c != closures_.end()) {
        c->state = Closure::State::opening;
    }
}

std::optional<int> Traffic::set_gate(int lane_id, double at, double seconds) {
    const Lane& l = lane(lane_id);
    if (l.is_turn() || at < l.begin + 8 || at > l.end) {
        return std::nullopt;
    }
    Gate gate;
    gate.id = next_number_++;
    gate.lane = lane_id;
    gate.at = at;
    gate.seconds = seconds;
    gates_.push_back(gate);
    return gate.id;
}

void Traffic::remove_gate(int gate) { std::erase_if(gates_, [&](const Gate& g) { return g.id == gate; }); }

// A place on the way that is already decided; nothing beyond that.
std::optional<Pose> Traffic::ahead(const Vehicle& v, double distance) const {
    double at = v.front + distance;
    int id = v.lanes.back(), turn = v.next_turn;
    std::size_t told = 0;
    while (at > lane(id).end) {
        const Lane& l = lane(id);
        const double over = at - l.end;
        if (l.is_turn()) {
            id = l.to;
            turn = id == lane(v.lanes.back()).to ? -1 : turn;
            if (turn < 0 && told < v.errand.size()) {
                turn = v.errand[told++];
            }
        } else if (turn >= 0) {
            id = turn;
            turn = -1;
        } else {
            return std::nullopt;
        }
        at = lane(id).begin + over;
    }
    return lane(id).path.at(at);
}

// Its front, measured along one of the lanes it stands on, even if that lies beyond the lane's end.
std::optional<double> Traffic::front_on(const Vehicle& v, int id) const {
    double beyond = v.front;
    for (std::size_t i = v.lanes.size(); i-- > 0;) {
        if (v.lanes[i] == id) {
            return beyond;
        }
        if (i > 0) {
            beyond += lane(v.lanes[i - 1]).end - lane(v.lanes[i]).begin;
        }
    }
    return std::nullopt;
}

double Traffic::aside_at(const Vehicle& v, double distance) const {
    const double most = kSwerve * std::max(0.0, distance);
    return v.aside + std::clamp(v.goal_aside - v.aside, -most, most);
}

Traffic::Side Traffic::side_of(const Vehicle& v) const {
    double least = std::min(v.aside, v.goal_aside), most = std::max(v.aside, v.goal_aside);
    for (const auto& [where, aside] : v.drift) {
        least = std::min(least, aside);
        most = std::max(most, aside);
    }
    const double half = kind(v).width / 2;
    return {least - half, most + half};
}

void Traffic::look_out_for_urgent() {
    rushes_.clear();
    for (std::size_t i = 0; i < vehicles_.size(); ++i) {
        const Vehicle& v = vehicles_[i];
        if (!v.urgent || v.standing || v.patience > kGivesUp) {
            continue;
        }
        Rush rush{i, {}, {}, {}};
        for (double d = -4; d < kMakeWay; d += 3) {
            const auto pose = ahead(v, d);
            if (!pose) {
                break;
            }
            rush.way.push_back(*pose);
        }
        // The junctions it will come to, as far as it knows its way.
        double far = 0, from = v.front;
        int id = v.lanes.back(), turn = v.next_turn;
        std::size_t told = 0;
        while (far < kMakeWay) {
            const Lane& l = lane(id);
            rush.lanes.push_back(id);
            if (l.is_turn()) {
                rush.junctions.push_back(l.junction);
                id = l.to;
                turn = told < v.errand.size() ? v.errand[told++] : -1;
                far += l.end - from;
            } else {
                far += l.end - from;
                if (turn < 0) {
                    break;
                }
                id = turn;
            }
            from = lane(id).begin;
        }
        rushes_.push_back(std::move(rush));
    }
}

bool Traffic::makes_way(const Vehicle& v) const {
    if (v.urgent || rushes_.empty()) {
        return false;
    }
    const Lane& l = lane(v.lanes.back());
    const Pose here = l.path.at(v.front);
    return std::ranges::any_of(rushes_, [&](const Rush& rush) {
        return std::ranges::any_of(rush.way, [&](const Pose& p) {
            const double x = here.at.x - p.at.x, z = here.at.z - p.at.z;
            if (std::hypot(x, z) > kBesideTheWay || std::abs(here.at.y - p.at.y) > 3) {
                return false;
            }
            // Not those on a street that crosses the way: they wait at the junction.
            return std::abs(here.along_x * p.along_x + here.along_z * p.along_z) > 0.8;
        });
    });
}

// Nobody drives beside or close behind it in the lane it left.
bool Traffic::may_return(const Vehicle& v) const {
    const auto found = on_lane_.find(v.lanes.back());
    if (found == on_lane_.end() || lane(v.lanes.back()).is_turn()) {
        return true;
    }
    constexpr double kLongWait = 25;
    const double half = kind(v).width / 2, rear = v.front - kind(v).whole_length();
    const Side now{v.aside - half, v.aside + half}, then{std::min(0.0, v.aside) - half, std::max(0.0, v.aside) + half};
    return std::ranges::none_of(found->second, [&](const Taken& taken) {
        const Vehicle& other = vehicles_[taken.vehicle];
        const Side side = side_of(other);
        const double careful = v.patience > kLongWait ? 2 : 3 + other.speed * 1.5;
        return other.id != v.id && taken.front > rear - careful && taken.rear < v.front + 1 && then.overlaps(side) && !now.overlaps(side);
    });
}

// Where it is, and where it may still get to before it stands.
std::vector<Body> Traffic::reach_of(const Vehicle& v, bool with_way) const {
    const Bodies b = bodies(v);
    std::vector<Body> out{b.vehicle};
    if (b.trailer) {
        out.push_back(*b.trailer);
    }
    if (with_way && v.speed > 0.3) {
        const double stops = v.speed * v.speed / (2 * kBrake) + v.speed * 0.4 + 0.5;
        for (double d = 1; d < stops + 1.9; d += 2) {
            const auto pose = ahead(v, std::min(d, stops));
            if (!pose) {
                break;
            }
            const double aside = aside_at(v, d);
            out.push_back({beside(*pose, aside), pose->along_x, pose->along_z, 0, 2, kind(v).width});
        }
    }
    return out;
}

// How far it can drive if it steers to one side, before any part of it touches something.
double Traffic::probe(const Vehicle& v, double aside, double horizon, const std::vector<Body>& others) const {
    const VehicleKind& k = kind(v);
    constexpr double kPiece = 1, kMargin = 0.15;
    const Body now = bodies(v).vehicle;  // it may already be closer to someone than it would like
    const double nose = (k.length - k.wheelbase) / 2;
    const auto place = [&](double d) -> std::optional<Spot> {
        if (d <= 0) {
            return behind(v, -d).at;
        }
        const auto pose = ahead(v, d);
        if (!pose) {
            return std::nullopt;
        }
        const double most = kSwerve * d, side = v.aside + std::clamp(aside - v.aside, -most, most);
        return beside(*pose, side);
    };
    for (double d = kPiece; d < horizon; d += kPiece) {
        const auto front = place(d - nose), rear = place(d - nose - k.wheelbase);
        if (!front || !rear) {
            return kLoss;
        }
        const double x = front->x - rear->x, z = front->z - rear->z, base = std::max(1e-6, std::hypot(x, z));
        const Body body{{(front->x + rear->x) / 2, (front->y + rear->y) / 2, (front->z + rear->z) / 2}, x / base, z / base, 0, k.length, k.width};
        if (std::ranges::any_of(others, [&](const Body& other) { return touch(body, other, touch(now, other, kMargin) ? 0.02 : kMargin); })) {
            return d - kPiece;
        }
    }
    return kLoss;
}

// For blue lights: takes whatever part of the road is free.
double Traffic::steer_past(Vehicle& v, double horizon) {
    const Pose here = lane(v.lanes.back()).path.at(v.front);
    std::vector<Body> others;
    for (const Vehicle& other : vehicles_) {
        if (other.id == v.id || std::hypot(lane(other.lanes.back()).path.at(other.front).at.x - here.at.x, lane(other.lanes.back()).path.at(other.front).at.z - here.at.z) > horizon + 16) {
            continue;
        }
        const Pose theirs = lane(other.lanes.back()).path.at(other.front);
        const bool same_way = theirs.along_x * here.along_x + theirs.along_z * here.along_z > 0.7;
        for (const Body& b : reach_of(other, !same_way)) {
            others.push_back(b);
        }
    }
    for (const Closure& c : closures_) {
        if (c.state == Closure::State::shut && !std::ranges::contains(c.working, v.id)) {
            for (double s = c.from; s <= c.to; s += 2) {
                const Pose pose = lane(c.lane).path.at(s);
                others.push_back({pose.at, pose.along_x, pose.along_z, 0, 2.2, 2.4});
            }
        }
    }
    const Lane& l = lane(v.lanes.back());
    const double half = kind(v).width / 2;
    const double left = l.way == Way::street || l.way == Way::paved || l.way == Way::dirt
                            ? -(2 * (l.way == Way::street ? streets::street_lanes[0] : l.way == Way::paved ? country::paved_lanes[0] : country::dirt_lanes[0]) + room_beside(v.lanes.back(), kind(v).width))
                        : l.way == Way::boulevard || l.way == Way::freeway ? -((l.number > 0 ? 8 : 4) - 1.8 - half)
                                                                           : 0;
    const double right = l.is_turn() ? 0 : l.number == 0 && (l.way == Way::boulevard || l.way == Way::freeway) ? 6 - half : room_beside(v.lanes.back(), kind(v).width);
    const double straight = v.halt && v.halt->lane == v.lanes.back() && v.halt->at - v.front < std::abs(v.halt->aside) / kSwerve + 6 ? v.halt->aside : 0;
    double best_side = straight, best_free = probe(v, straight, horizon, others), best_score = std::min(best_free, horizon);
    if (best_free < horizon && !l.is_turn()) {
        // In front of a bend it has to be back in its lane.
        const bool bends = v.next_turn >= 0 && lane(v.next_turn).bend > 20;
        const double most = bends ? (l.end - v.front) * kSwerve : kLoss;
        for (double side = left; side <= right + 1e-6; side += 0.4) {
            if (std::abs(side) > most) {
                continue;
            }
            const double free = probe(v, side, horizon, others);
            const double score = std::min(free, horizon) - std::abs(side - straight) - 0.5 * std::abs(side - v.goal_aside);
            if (score > best_score) {
                best_score = score;
                best_side = side;
                best_free = free;
            }
        }
    }
    v.goal_aside = best_side;
    return best_free;
}

// Nobody else drives into a vehicle with blue lights that has come over to their side.
double Traffic::clear_of_urgent(const Vehicle& v, double horizon) const {
    double free = kLoss;
    const Pose here = lane(v.lanes.back()).path.at(v.front);
    for (const Vehicle& other : vehicles_) {
        if (!other.urgent || other.id == v.id) {
            continue;
        }
        const Pose theirs = lane(other.lanes.back()).path.at(other.front);
        if (std::hypot(theirs.at.x - here.at.x, theirs.at.z - here.at.z) < horizon + 14) {
            free = std::min(free, probe(v, v.goal_aside, horizon, reach_of(other, false)));
        }
    }
    return free;
}

// Distance to the line where it has to wait before a closure; sees to it that it steers round what is closed.
double Traffic::heed_closures(Vehicle& v, double time, double seconds, bool& passing) {
    double room = kLoss;
    const Lane& l = lane(v.lanes.back());
    const double length = kind(v).whole_length();
    for (Closure& c : closures_) {
        if (std::ranges::contains(c.working, v.id)) {
            continue;
        }
        const bool inside = std::ranges::contains(c.inside, v.id);
        for (int side = 0; side < 2; ++side) {
            const int its_lane = side == 0 ? c.lane : c.other;
            if (inside) {
                if (side == 0 && v.lanes.back() == c.lane && c.state != Closure::State::clearing) {
                    // Back again when all of it is past.
                    v.goal_aside = v.front > c.zone[0][0] && v.front < c.to + length * 0.8 ? c.pass : 0;
                    passing = true;
                }
                passing = passing || v.lanes.back() == its_lane;
                continue;
            }
            const double to_zone = v.lanes.back() == its_lane                   ? c.zone[side][0] - v.front
                                   : l.is_turn() && l.to == its_lane            ? l.end - v.front + c.zone[side][0] - lane(its_lane).begin
                                                                                : kLoss;
            if (to_zone < -0.5 || to_zone > kLoss / 2) {
                continue;  // it is past, or came out of nowhere behind the line
            }
            if (to_zone < v.speed * v.speed / (2 * kBrake) + v.speed * 2 * seconds + 3) {
                const int others = 1 - side;
                c.asked[side] = time;
                const bool rushed = !v.urgent && std::ranges::any_of(rushes_, [&](const Rush& r) { return std::ranges::contains(r.lanes, c.lane) || std::ranges::contains(r.lanes, c.other); });
                const bool they_wait = time - c.asked[others] < 0.5;
                const bool their_turn = c.side == side && they_wait && time - c.since > kOwnTurn && !v.urgent;
                if (c.state == Closure::State::shut && !rushed && !their_turn && (c.inside.empty() || c.side == side)) {
                    if (c.side != side || !they_wait) {
                        c.since = time;
                    }
                    c.side = side;
                    c.inside.push_back(v.id);
                    passing = true;
                    continue;
                }
            }
            room = std::min(room, to_zone - 0.3);
        }
    }
    return room;
}

void Traffic::tidy_closures() {
    for (Closure& c : closures_) {
        std::erase_if(c.inside, [&](ThingId id) {
            const Vehicle* v = find(id);
            if (v == nullptr) {
                return true;
            }
            for (int side = 0; side < 2; ++side) {
                const auto front = front_on(*v, side == 0 ? c.lane : c.other);
                if (front && *front - kind(*v).whole_length() < c.zone[side][1] && *front > c.zone[side][0] - 12) {
                    return false;
                }
            }
            return true;
        });
        if (c.state == Closure::State::clearing && c.inside.empty()) {
            c.state = Closure::State::shut;
        }
    }
    std::erase_if(closures_, [](const Closure& c) { return c.state == Closure::State::opening && c.inside.empty(); });
}

double Traffic::heed_gates(Vehicle& v, double seconds) {
    double room = kLoss;
    for (Gate& g : gates_) {
        if (v.lanes.back() != g.lane || v.front > g.at + 0.1 || v.urgent || v.halt || std::ranges::contains(g.passed, v.id)) {
            continue;
        }
        room = std::min(room, g.at - v.front);
        if (g.at - v.front < 1 && v.speed < 0.3) {
            if (g.waits != v.id) {
                g.waits = v.id;
                g.waited = 0;
            }
            g.waited += seconds;
            if (g.waited >= g.seconds) {
                g.passed.push_back(v.id);
                g.waits = 0;
                room = kLoss;
            }
        }
    }
    return room;
}

void Traffic::drive(std::size_t index, double time, double seconds) {
    Vehicle& v = vehicles_[index];
    const VehicleKind& k = kind(v);
    const Lane& l = lane(v.lanes.back());
    if (v.standing) {
        v.speed = 0;
        v.patience = 0;
        return;
    }
    if (v.next_turn < 0) {
        v.next_turn = choose_turn(v);  // the road may have been joined to others since
    }
    const double horizon = v.speed * v.speed / (2 * kBrake) + v.speed * 1.5 + 8;

    // The speed that the road allows, here and in the bends ahead.
    const auto limit = [&](const Lane& on, double at) {
        constexpr double kHastyBend = 1.15;
        return on.limit_at(at) * v.eagerness * (on.is_turn() ? std::min(v.pace, kHastyBend) : v.pace);
    };
    double wanted = std::min(k.top_speed, limit(l, v.front));
    double d = 2;
    for (double s = v.front + 2; s < l.end && d < horizon; s += 2, d += 2) {
        wanted = std::min(wanted, std::sqrt(std::pow(limit(l, s), 2) + 2 * kBrake * d));
    }
    const double to_end = l.end - v.front;
    const int next = l.is_turn() ? l.to : v.next_turn;
    if (next >= 0 && to_end < horizon) {
        const Lane& after = lane(next);
        for (double s = 0; s < after.end - after.begin && to_end + s < horizon; s += 2) {
            wanted = std::min(wanted, std::sqrt(std::pow(limit(after, after.begin + s), 2) + 2 * kBrake * (to_end + s)));
        }
    }

    bool passing = false;
    double room = heed_closures(v, time, seconds, passing);
    room = std::min(room, heed_gates(v, seconds));
    const double to_halt = v.halt && v.halt->lane == v.lanes.back() && v.halt->at >= v.front - 0.1 ? v.halt->at - v.front : kLoss;
    room = std::min(room, to_halt);
    for (const auto& [id, block] : blocks_) {
        if (block.lane == v.lanes.back() && v.front < block.from) {
            room = std::min(room, block.from - v.front - 0.5);
        } else if (block.lane == next) {
            room = std::min(room, to_end + block.from - lane(next).begin - 0.5);
        }
    }
    v.gives_way = false;
    if (v.held) {
        wanted = std::min(wanted, std::max(0.0, v.speed - kBrake * seconds));  // gently, wherever that is
    }
    if (v.urgent) {
        room = std::min(room, steer_past(v, std::max(horizon, 34.0)) - 0.6);
    } else if (!passing) {
        if (makes_way(v)) {
            // Over to the side, and wait until they are past.
            v.gives_way = true;
            const double before_end = std::max(0.0, to_end - 1) * kSwerve + 0.5;
            const double goal = l.is_turn() ? 0 : std::min({room_beside(v.lanes.back(), k.width), kMostAside, before_end});
            v.goal_aside = to_halt < kLoss ? std::max(v.halt->aside, goal) : std::max(goal, std::min(v.aside, goal + kMostAside));
            if (!l.is_turn()) {
                const double rolls = std::abs(v.goal_aside - v.aside) > 0.06 ? 2.5 : 0;
                wanted = std::min(wanted, std::max(rolls, v.speed - kBrake * seconds));
            }
        } else if (to_halt < std::abs(v.halt ? v.halt->aside : 0) / kSwerve + 5) {
            v.goal_aside = v.halt->aside;
        } else if (const double usual = l.is_turn() ? 0 : std::min(v.beside, std::max(0.0, to_end - 1) * kSwerve); v.goal_aside != usual || v.aside != usual) {
            v.goal_aside = usual;
            if (v.aside > usual + 0.6 && !may_return(v)) {
                v.goal_aside = v.aside;
                wanted = 0;
            }
        }
    }
    if (!v.urgent) {
        room = std::min(room, free_way(v, index, horizon + 20) - (to_halt < kLoss ? v.halt->gap : kGap));
        room = std::min(room, clear_of_urgent(v, std::min(horizon, 16.0)) - 0.6);
    }
    room = std::min(room, clear_of_obstacles(v, std::min(horizon, 24.0)) - kObstacleRoom);
    if (!l.is_turn()) {
        // Decide in time to stop in front of the junction.
        const double back = v.next_turn >= 0 && lane(v.next_turn).bend > kSharpestWay ? kTurningBack : 0;
        if (!v.may_cross && to_halt > to_end && to_end - back < v.speed * v.speed / (2 * kBrake) + v.speed * 2 * seconds + 3 && v.next_turn >= 0) {
            try_to_cross(v, time);
        }
        if (!v.may_cross) {
            room = std::min(room, to_end - back - 0.2);
        }
    }
    room = std::max(0.0, room);
    wanted = std::min({wanted, stopping_speed(room), room / kHeadway + 0.5});
    v.speed = std::min({wanted, v.speed + kSpeedUp * (v.urgent ? 1.5 : 1) * seconds, room / seconds});
    v.speed = std::max(0.0, v.speed);
    v.patience = v.speed < 0.1 ? v.patience + seconds : 0;
    const double moved = v.speed * seconds;
    v.front += moved;

    // Aside, only while it rolls. One that is stuck across the road may work itself free.
    if (v.aside != v.goal_aside || !v.drift.empty()) {
        if (v.drift.empty()) {
            v.drift.emplace_back(v.driven, v.aside);
        }
        const double most = kSwerve * moved;
        v.aside += std::clamp(v.goal_aside - v.aside, -most, most);
        if (v.urgent && v.patience > kGivesUp / 2) {
            const double slide = std::clamp(v.goal_aside - v.aside, -kCreep * seconds, kCreep * seconds);
            v.aside += slide;
            for (auto& [where, aside] : v.drift) {
                aside += slide;
            }
            // Not into anyone who stands beside it.
            const Bodies mine = bodies(v);
            const bool touches = std::ranges::any_of(vehicles_, [&](const Vehicle& other) {
                if (other.id == v.id) {
                    return false;
                }
                const Bodies theirs = bodies(other);
                return touch(mine.vehicle, theirs.vehicle, 0.1) || (theirs.trailer && touch(mine.vehicle, *theirs.trailer, 0.1));
            });
            if (touches) {
                v.aside -= slide;
                for (auto& [where, aside] : v.drift) {
                    aside -= slide;
                }
            }
        }
        if (moved > 0) {
            v.drift.emplace_back(v.driven + moved, v.aside);
        }
        while (v.drift.size() > 1 && v.drift[1].first < v.driven + moved - k.whole_length() - 1) {
            v.drift.pop_front();
        }
        if (std::ranges::all_of(v.drift, [&](const auto& entry) { return std::abs(entry.second - v.aside) < 1e-6; })) {
            v.drift.clear();
        }
    }
    v.driven += moved;
    if (to_halt - moved < 0.06) {
        v.standing = true;
        v.speed = 0;
    }

    // On to the next lane, and off the last ones.
    while (v.front > lane(v.lanes.back()).end) {
        const Lane& done = lane(v.lanes.back());
        const int onto = done.is_turn() ? done.to : v.next_turn;
        const double over = v.front - done.end;
        v.lanes.push_back(onto);
        v.front = lane(onto).begin + over;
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
            std::erase(crossing_[left.junction], v.id);
        }
    }
}

void Traffic::step(double time, double seconds, const std::vector<Obstacle>& obstacles) {
    obstacles_.clear();
    for (const Obstacle& o : obstacles) {
        obstacles_[cell_of(o.at.x, o.at.z)].push_back(o);
    }
    look_out_for_urgent();
    for (std::size_t i = 0; i < vehicles_.size(); ++i) {
        index_lanes();
        drive(i, time, seconds);
    }
    tidy_closures();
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

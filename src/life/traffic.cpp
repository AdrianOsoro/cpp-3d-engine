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
constexpr double kFairWait = 12, kUnfairWait = 45;  // seconds; whoever waited this long goes before the others

std::pair<int, int> cell_of(double x, double z) { return {static_cast<int>(std::floor(x / kCell)), static_cast<int>(std::floor(z / kCell))}; }

// The speed from which it can still stop within this distance.
double stopping_speed(double distance) { return distance <= 0 ? 0 : std::sqrt(2 * kBrake * distance); }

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
    for (std::size_t i = v.lanes.size(); i-- > 0;) {
        const Lane& l = lane(v.lanes[i]);
        if (s >= l.begin || i == 0) {
            return l.path.at(s);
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

int Traffic::choose_turn(const Vehicle& v) {
    const Lane& l = lane(v.lanes.back());
    if (l.is_turn() || l.turns.empty()) {
        return -1;
    }
    if (v.errand) {
        if (const auto told = v.errand->turns.find(v.lanes.back()); told != v.errand->turns.end()) {
            return told->second;
        }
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
        const double weight = turn.bend < 30 ? 3 : 1;  // most drive straight on
        total += weight;
        choices.emplace_back(id, weight);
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

bool Traffic::send(ThingId id, std::optional<Errand> errand) {
    const auto v = std::ranges::find(vehicles_, id, &Vehicle::id);
    if (v == vehicles_.end()) {
        return false;
    }
    v->errand = std::move(errand);
    if (!v->may_cross && !lane(v->lanes.back()).is_turn()) {
        v->next_turn = choose_turn(*v);
    }
    return true;
}

void Traffic::remove(std::size_t index) {
    const ThingId id = vehicles_[index].id;
    for (auto& [junction, inside] : crossing_) {
        std::erase(inside, id);
    }
    vehicles_.erase(vehicles_.begin() + static_cast<std::ptrdiff_t>(index));
}

// Asks for the junction ahead. Whoever has it can cross without stopping for another vehicle.
bool Traffic::try_to_cross(Vehicle& v, double time) {
    const Lane& turn = lane(v.next_turn);
    const Junction& junction = network_.junctions()[static_cast<std::size_t>(turn.junction)];
    if (junction.signals && turn.north_south >= 0 && lamp_for(junction.phase(time), turn.north_south == 1) != Lamp::green) {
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
    if (const auto beyond = on_lane_.find(turn.to); beyond != on_lane_.end()) {
        for (const Taken& other : beyond->second) {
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
                    if (std::abs(ahead) <= 0.6 && side < half && std::abs(o.at.y - pose.at.y) < 2.5) {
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
    double wanted = std::min(k.top_speed, l.limit_at(v.front) * v.eagerness);
    double d = 2;
    for (double s = v.front + 2; s < l.end && d < horizon; s += 2, d += 2) {
        wanted = std::min(wanted, std::sqrt(std::pow(l.limit_at(s) * v.eagerness, 2) + 2 * kBrake * d));
    }
    const double to_end = l.end - v.front;
    const int next = l.is_turn() ? l.to : v.next_turn;
    if (next >= 0 && to_end < horizon) {
        const Lane& after = lane(next);
        for (double s = 0; s < after.end - after.begin && to_end + s < horizon; s += 2) {
            wanted = std::min(wanted, std::sqrt(std::pow(after.limit_at(after.begin + s) * v.eagerness, 2) + 2 * kBrake * (to_end + s)));
        }
    }

    double room = free_way(v, index, horizon + 20) - kGap;
    room = std::min(room, clear_of_obstacles(v, std::min(horizon, 24.0)) - kObstacleRoom);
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
    if (v.errand && v.errand->last_lane == v.lanes.back()) {
        room = std::min(room, v.errand->stop_at - v.front);
    }
    if (v.errand && v.errand->hold && !l.is_turn()) {
        wanted = std::min(wanted, v.speed - kBrake * seconds);
    }
    room = std::max(0.0, room);
    wanted = std::min({wanted, stopping_speed(room), room / kHeadway + 0.5});
    v.speed = std::min({wanted, v.speed + kSpeedUp * seconds, room / seconds});
    v.speed = std::max(0.0, v.speed);
    v.patience = v.speed < 0.1 ? v.patience + seconds : 0;
    v.front += v.speed * seconds;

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
    for (std::size_t i = 0; i < vehicles_.size(); ++i) {
        index_lanes();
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

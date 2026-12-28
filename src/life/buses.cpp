#include "life/buses.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <queue>

#include "life/network.hpp"
#include "life/traffic.hpp"
#include "life/walkways.hpp"

namespace transit {

namespace {

constexpr double kBusLength = 9.4, kCoachLength = 10.9, kHalfWidth = 1.27;
constexpr double kTightest = 7.65;               // of the turns a city bus can take
constexpr double kReach = 105;                   // buses are put on the road this near to a player
constexpr double kPace = 0.8, kPerSignal = 7;    // of the timetable: a share of the speed limit, and seconds at each junction
const std::vector<double> kBusDoors{3.5, -0.2}, kCoachDoors{4.3};
const std::vector<Spot> kBusSeats{{0.75, 0.55, 2.2}, {0.75, 0.55, 1}, {0.75, 0.55, -1.5}, {-0.75, 0.55, -2.6}, {0.75, 0.55, -2.6}, {-0.75, 0.55, -3.7}};
const std::vector<Spot> kCoachSeats{{0.75, 1.1, 2.6}, {-0.75, 1.1, 2.6}, {0.75, 1.1, 0.8}, {-0.75, 1.1, 0.8}, {0.75, 1.1, -1}, {-0.75, 1.1, -1}};

double flat(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

// The lane that passes a stop, and how far along it that is.
std::optional<std::pair<int, double>> lane_at(const Network& network, const metro::BusStop& stop) {
    const Spot on_lane{stop.x - stop.away_x * stop.lane, stop.y, stop.z - stop.away_z * stop.lane};
    double best = 1.2;
    std::optional<std::pair<int, double>> found;
    for (const Stretch& s : network.stretches(region_of(stop.x, stop.z))) {
        const Lane& lane = network.lanes()[static_cast<std::size_t>(s.lane)];
        for (double at = s.from; at <= s.to; at += 1) {
            const Pose pose = lane.path.at(at);
            const double ahead = (on_lane.x - pose.at.x) * pose.along_x + (on_lane.z - pose.at.z) * pose.along_z;
            if (const double off = flat(pose.at, on_lane); off < best && pose.along_x * stop.along_x + pose.along_z * stop.along_z > 0.9) {
                best = off;
                found = {s.lane, at + ahead};
            }
        }
    }
    return found;
}

double seconds_for(double blocks, double limit) { return blocks / (limit * kPace); }

// The quickest way from one lane to another: the turns in order. Nothing if there is none that a bus can take.
std::optional<std::vector<int>> way_between(const Network& network, int from, int to) {
    const auto& lanes = network.lanes();
    std::map<int, double> cost{{from, 0}};
    std::map<int, int> came_by;
    using Entry = std::pair<double, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
    open.push({0, from});
    while (!open.empty()) {
        const auto [so_far, id] = open.top();
        open.pop();
        if (id == to && so_far > 0) {
            break;
        }
        if (so_far > cost[id]) {
            continue;
        }
        for (const int turn_id : lanes[static_cast<std::size_t>(id)].turns) {
            const Lane& turn = lanes[static_cast<std::size_t>(turn_id)];
            const Lane& next = lanes[static_cast<std::size_t>(turn.to)];
            if (turn.radius < kTightest || turn.bend > 150 || (next.way != Way::street && next.way != Way::boulevard)) {
                continue;
            }
            const double total = so_far + seconds_for(next.end - next.begin, 8) + kPerSignal;
            if (const auto known = cost.find(turn.to); known == cost.end() || total < known->second - 1e-9) {
                cost[turn.to] = total;
                came_by[turn.to] = turn_id;
                open.push({total, turn.to});
            }
        }
    }
    if (!came_by.contains(to)) {
        return std::nullopt;
    }
    std::vector<int> turns;
    for (int id = to; turns.empty() || id != from;) {
        turns.push_back(came_by.at(id));
        id = lanes[static_cast<std::size_t>(turns.back())].from;
    }
    std::ranges::reverse(turns);
    return turns;
}

}  // namespace

std::optional<Buses::Line> Buses::trace(const Scene& scene, const metro::BusLine& plan, const metro::BusPlan& all, const std::vector<int>& ids) {
    const auto& lanes = scene.network.lanes();
    Line line{plan.number, plan.colour, {}, {}, {}};
    std::vector<double> middles;
    for (const int stop : plan.stops) {
        const auto on = lane_at(scene.network, all.stops[static_cast<std::size_t>(stop)]);
        if (!on) {
            return std::nullopt;
        }
        line.calls.push_back({ids[static_cast<std::size_t>(stop)], on->first, on->second + kBusLength / 2, 0, 0});
    }
    if (line.calls.size() < 2) {
        return std::nullopt;
    }
    double clock = 0;
    for (std::size_t i = 0; i < line.calls.size(); ++i) {
        const Call& from = line.calls[i];
        Call& to = line.calls[(i + 1) % line.calls.size()];
        line.lanes.push_back(from.lane);
        const auto limit = [&](int lane) { return std::min(10.0, static_cast<double>(lanes[static_cast<std::size_t>(lane)].limit_at((lanes[static_cast<std::size_t>(lane)].begin + lanes[static_cast<std::size_t>(lane)].end) / 2))); };
        if (from.lane == to.lane && to.front > from.front) {
            to.run = seconds_for(to.front - from.front, limit(to.lane)) + 4;
        } else {
            const auto turns = way_between(scene.network, from.lane, to.lane);
            if (!turns) {
                return std::nullopt;
            }
            double seconds = seconds_for(lanes[static_cast<std::size_t>(from.lane)].end - from.front, limit(from.lane));
            for (const int turn : *turns) {
                const Lane& t = lanes[static_cast<std::size_t>(turn)];
                line.turns.push_back(turn);
                const bool last = t.to == to.lane && turn == turns->back();
                const Lane& next = lanes[static_cast<std::size_t>(t.to)];
                if (!last) {
                    line.lanes.push_back(t.to);
                }
                seconds += kPerSignal + seconds_for(t.end - t.begin, 5) + seconds_for((last ? to.front : next.end) - next.begin, limit(t.to));
            }
            to.run = seconds + 4;
        }
        clock += to.run + kDwell;
        to.due = clock;
    }
    // The first call's hour is the end of the round, which is also its beginning.
    line.round = clock;
    line.calls[0].due = 0;
    line.buses = std::clamp(static_cast<int>(std::lround(line.round / 75)), 2, 5);
    line.offset = unit_at(seed_, plan.number, static_cast<int>(all.stops.size()), static_cast<int>(lines_.size())) * line.round;
    return line;
}

// Learns the lines of a city as soon as the whole city is known to the traffic.
void Buses::explore(Scene& scene, Stops& stops) {
    for (const Viewer& viewer : scene.viewers) {
        const RegionKey middle = region_of(viewer.at.x, viewer.at.z);
        for (int i = -1; i <= 1; ++i) {
            for (int k = -1; k <= 1; ++k) {
                const RegionKey region{middle.first + i, middle.second + k};
                if (seen_.contains(region) || Network::is_old_town(region) || !scene.network.has(region)) {
                    continue;
                }
                seen_.insert(region);
                const auto site = scene.network.atlas().city(region.first, region.second);
                if (!site) {
                    continue;
                }
                const metro::BusPlan plan = metro::bus_plan(*site);
                std::vector<int> ids;
                for (const metro::BusStop& s : plan.stops) {
                    const double half = 3.4;
                    ids.push_back(stops.add({s.name, {s.x - s.along_x * half, s.y, s.z - s.along_z * half}, {s.x + s.along_x * half, s.y, s.z + s.along_z * half}, s.away_x, s.away_z, 0.6, s.coach ? 5 : 7}));
                    if (s.coach) {
                        if (const auto on = lane_at(scene.network, s)) {
                            coach_stops_.push_back({ids.back(), on->first, on->second + kCoachLength / 2});
                        }
                    }
                }
                for (const metro::BusLine& l : plan.lines) {
                    if (auto line = trace(scene, l, plan, ids)) {
                        lines_.push_back(std::move(*line));
                    }
                }
            }
        }
    }
}

void Buses::doors(Scene& scene, ThingId& id, bool open, std::string_view look, const Body& body) {
    if (id != 0 && (!open || scene.lost(id))) {
        scene.orders.remove.push_back(id);
        id = 0;
    } else if (open && id == 0) {
        id = scene.take_ids(1);
        scene.orders.models.push_back({id, look_named(scene.fleet, look), body.middle, yaw_of(body.along_x, body.along_z), static_cast<float>(body.pitch)});
    }
}

// Puts the buses on the road that the timetable wants there and that are missing.
void Buses::send_out(Scene& scene, std::size_t index) {
    const Line& line = lines_[index];
    const int wanted = std::clamp(static_cast<int>(std::ceil(line.buses * rush(scene.hour))), 1, line.buses);
    const auto& lanes = scene.network.lanes();
    for (int number = 0; number < wanted; ++number) {
        if (std::ranges::any_of(buses_, [&](const Bus& b) { return b.line == index && b.number == number; })) {
            continue;
        }
        double& again = again_[{index, number}];
        if (scene.time < again) {
            continue;
        }
        again = scene.time + 1;
        // Where it is by now: between which two calls, and how far.
        const double clock = std::fmod(scene.time + line.offset + number * line.round / line.buses, line.round);
        std::size_t next = 1;
        while (next < line.calls.size() && line.calls[next].due <= clock) {
            ++next;
        }
        const Call& to = line.calls[next % line.calls.size()];
        const double due = next == line.calls.size() ? line.round : to.due;
        const double part = clamp01(1 - (due - Buses::kDwell - clock) / to.run);
        const Call& from = line.calls[next - 1];
        // Walk that share of the way.
        std::vector<int> way{from.lane};
        auto turn = std::ranges::find_if(line.turns, [&](int t) { return lanes[static_cast<std::size_t>(t)].from == from.lane; });
        while (way.back() != to.lane && turn != line.turns.end() && way.size() < 12) {
            way.push_back(lanes[static_cast<std::size_t>(*turn)].to);
            const int now = way.back();
            turn = std::ranges::find_if(line.turns, [&](int t) { return lanes[static_cast<std::size_t>(t)].from == now; });
        }
        const auto end_of = [&](std::size_t i) { return i + 1 == way.size() ? to.front : lanes[static_cast<std::size_t>(way[i])].end; };
        const auto start_of = [&](std::size_t i) { return i == 0 ? from.front : lanes[static_cast<std::size_t>(way[i])].begin; };
        double whole = 0;
        for (std::size_t i = 0; i < way.size(); ++i) {
            whole += end_of(i) - start_of(i);
        }
        double left = whole * part;
        std::size_t i = 0;
        while (i + 1 < way.size() && left > end_of(i) - start_of(i)) {
            left -= end_of(i) - start_of(i);
            ++i;
        }
        const Lane& lane = lanes[static_cast<std::size_t>(way[i])];
        const double front = std::clamp(start_of(i) + left, lane.begin + kBusLength + 4.5, i + 1 == way.size() ? to.front - 3 : lane.end - 1);
        const Spot at = lane.path.at(front - kBusLength / 2).at;
        if (scene.nearest_viewer(at.x, at.z) > kReach || !scene.is_built(at.x, at.z) || !scene.may_appear(at)) {
            continue;
        }
        if (const auto id = scene.add_vehicle(way[i], front, "city bus " + line.colour)) {
            scene.traffic.follow(*id, line.turns);
            scene.traffic.halt_at(*id, to.lane, to.front);
            Bus bus{*id, index, number, next % line.calls.size()};
            bus.due = scene.time + due - clock;
            buses_.push_back(std::move(bus));
        }
    }
}

void Buses::run_bus(Scene& scene, Bus& bus, const Stops& stops, std::vector<Berth>& berths) {
    const Line& line = lines_[bus.line];
    const ::Vehicle& v = *scene.traffic.find(bus.id);
    const Call& call = line.calls[bus.next];
    const Body body = scene.traffic.bodies(v).vehicle;
    bus.body = {body.middle, body.along_x, body.along_z, body.pitch, &kBusSeats, -1, 0, 0, v.speed, kFirstKey + bus.id};
    if (bus.stands < 0 && v.lanes.back() == call.lane && std::abs(v.front - call.front) < 0.35 && v.speed < 0.15) {
        bus.stands = 0;
    }
    bus.open = false;
    if (bus.stands >= 0) {
        bus.stands += scene.seconds;
        const double leaves = std::max(bus.due - scene.time, kDwell - bus.stands);
        if (leaves <= 0) {
            bus.late = scene.time - bus.due;
            bus.stands = -1;
            const Call& after = line.calls[(bus.next + 1) % line.calls.size()];
            bus.next = (bus.next + 1) % line.calls.size();
            bus.due += after.run + kDwell;
            scene.traffic.halt_at(bus.id, after.lane, after.front);
        } else if (bus.stands > 0.8 && leaves > 1.4) {
            bus.open = true;
            bus.body.stop = call.stop;
            bus.body.since = bus.stands - 0.8;
            bus.body.left = leaves - 1.4;
            Berth berth{call.stop, {}, bus.body.since, bus.body.left, bus.body.vehicle};
            for (const double door : kBusDoors) {
                const double out = kKerbSide * (kHalfWidth + 0.75);
                berth.doors.push_back({body.middle.x + body.along_x * door - body.along_z * out, stops.place(call.stop).from.y, body.middle.z + body.along_z * door + body.along_x * out});
            }
            berths.push_back(std::move(berth));
        }
    }
    doors(scene, bus.doors, bus.open, "city bus doors open", body);
    const float yaw = yaw_of(body.along_x, body.along_z), pitch = static_cast<float>(body.pitch);
    if (bus.badge != 0 && scene.lost(bus.badge)) {
        scene.orders.remove.push_back(bus.badge);
        bus.badge = 0;
    } else if (bus.badge == 0) {
        bus.badge = scene.take_ids(1);
        bus.badge_at = body.middle;
        scene.orders.models.push_back({bus.badge, look_named(scene.fleet, std::format("route {} bus", line.number)), body.middle, yaw, pitch});
    } else if (flat(bus.badge_at, body.middle) > 0.004) {
        bus.badge_at = body.middle;
        scene.orders.steps.push_back({bus.badge, body.middle, yaw, pitch});
    }
}

void Buses::run_coaches(Scene& scene, const Stops& stops, std::vector<Berth>& berths) {
    for (const ::Vehicle& v : scene.traffic.vehicles()) {
        const bool is_coach = scene.fleet.kinds[static_cast<std::size_t>(v.kind)].name == "coach";
        if (is_coach && std::ranges::none_of(coaches_, [&](const Coach& c) { return c.id == v.id; })) {
            coaches_.push_back({v.id, {}});
        }
    }
    for (Coach& coach : coaches_) {
        const ::Vehicle& v = *scene.traffic.find(coach.id);
        const Body body = scene.traffic.bodies(v).vehicle;
        coach.body = {body.middle, body.along_x, body.along_z, body.pitch, &kCoachSeats, -1, 0, 0, v.speed, kFirstKey + coach.id};
        coach.open = false;
        if (coach.stop < 0) {
            for (std::size_t i = 0; i < coach_stops_.size(); ++i) {
                const CoachStop& s = coach_stops_[i];
                if (s.lane == v.lanes.back() && s.front - v.front > v.speed * v.speed / 5 + 2 && !coach.served.contains(static_cast<int>(i))) {
                    coach.stop = static_cast<int>(i);
                    scene.traffic.halt_at(coach.id, s.lane, s.front);
                    break;
                }
            }
        }
        if (coach.stop >= 0) {
            const CoachStop& s = coach_stops_[static_cast<std::size_t>(coach.stop)];
            constexpr double kRest = 22;
            if (coach.stands < 0 && v.lanes.back() == s.lane && std::abs(v.front - s.front) < 0.35 && v.speed < 0.15) {
                coach.stands = 0;
            }
            if (coach.stands >= 0) {
                coach.stands += scene.seconds;
                if (coach.stands > kRest) {
                    coach.served.insert(coach.stop);
                    coach.stop = -1;
                    coach.stands = -1;
                    scene.traffic.halt_at(coach.id, -1, 0);
                } else if (coach.stands > 0.8 && coach.stands < kRest - 1.4) {
                    coach.open = true;
                    coach.body.stop = s.stop;
                    coach.body.since = coach.stands - 0.8;
                    coach.body.left = kRest - 1.4 - coach.stands;
                    const double out = kKerbSide * (kHalfWidth + 0.75), door = kCoachDoors[0];
                    berths.push_back({s.stop, {{body.middle.x + body.along_x * door - body.along_z * out, stops.place(s.stop).from.y, body.middle.z + body.along_z * door + body.along_x * out}}, coach.body.since, coach.body.left, coach.body.vehicle});
                }
            }
        }
        doors(scene, coach.doors, coach.open, "coach doors open", body);
    }
}

void Buses::step(Scene& scene, Stops& stops, std::vector<Berth>& berths) {
    explore(scene, stops);
    const auto is_gone = [&](auto& bus) {
        if (scene.traffic.find(bus.id) != nullptr) {
            return false;
        }
        if (bus.doors != 0) {
            scene.orders.remove.push_back(bus.doors);
        }
        if constexpr (requires { bus.badge; }) {
            if (bus.badge != 0) {
                scene.orders.remove.push_back(bus.badge);
            }
        }
        return true;
    };
    std::erase_if(buses_, is_gone);
    std::erase_if(coaches_, is_gone);
    for (std::size_t i = 0; i < lines_.size(); ++i) {
        send_out(scene, i);
    }
    for (Bus& bus : buses_) {
        run_bus(scene, bus, stops, berths);
    }
    run_coaches(scene, stops, berths);
}

std::optional<std::uint64_t> Buses::find(const Scene& scene, ThingId thing) const {
    // A vehicle's own model has its id; those who sit in it have the ids right after.
    constexpr ThingId kCrew = 8;
    static_cast<void>(scene);
    for (const Bus& b : buses_) {
        if ((thing >= b.id && thing < b.id + kCrew) || (thing != 0 && thing == b.doors)) {
            return b.body.vehicle;
        }
    }
    for (const Coach& c : coaches_) {
        if ((thing >= c.id && thing < c.id + kCrew) || (thing != 0 && thing == c.doors)) {
            return c.body.vehicle;
        }
    }
    return std::nullopt;
}

std::optional<std::uint64_t> Buses::open_door_near(const Spot& at, double reach) const {
    std::optional<std::uint64_t> best;
    const auto look = [&](const auto& bus, const std::vector<double>& doors) {
        for (const double door : doors) {
            const Carriage& b = bus.body;
            const Spot place{b.at.x + b.along_x * door - b.along_z * kKerbSide * kHalfWidth, b.at.y, b.at.z + b.along_z * door + b.along_x * kKerbSide * kHalfWidth};
            if (bus.open && flat(place, at) < reach && std::abs(place.y - at.y) < 3) {
                reach = flat(place, at);
                best = b.vehicle;
            }
        }
    };
    for (const Bus& b : buses_) {
        look(b, kBusDoors);
    }
    for (const Coach& c : coaches_) {
        look(c, kCoachDoors);
    }
    return best;
}

std::optional<Carriage> Buses::carriage(std::uint64_t key) const {
    for (const Bus& b : buses_) {
        if (b.body.vehicle == key) {
            return b.body;
        }
    }
    for (const Coach& c : coaches_) {
        if (c.body.vehicle == key) {
            return c.body;
        }
    }
    return std::nullopt;
}

std::string Buses::summary() const { return buses_.empty() && coaches_.empty() ? "" : std::format("{} buses on their lines, {} coaches", buses_.size(), coaches_.size()); }

}  // namespace transit

#include "life/guided.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>

#include "core/noise.hpp"
#include "life/network.hpp"
#include "life/places.hpp"
#include "life/ships.hpp"
#include "life/walkways.hpp"

namespace transit {

namespace {

constexpr double kShown = 118, kGone = 148;     // blocks from a player
constexpr double kDoorsAfter = 0.8, kDoorsBefore = 1.4;  // seconds between standing and open doors, and the other way
constexpr double kWarning = 12;                 // seconds from the first red light to the train
constexpr double kBarrierWaits = 1.5, kBarrierTakes = 2.5;
constexpr double kRaised = -82;                 // degrees
constexpr double kCars = 64;                    // more than any train has, for keys
constexpr double kLeanRate = 14;                // degrees a second
constexpr double kDegrees = 180 / std::numbers::pi;

double flat(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }
std::uint64_t key_of(std::size_t vehicle, std::size_t car) { return vehicle * static_cast<std::uint64_t>(kCars) + car + 1; }
std::size_t vehicle_of(std::uint64_t key) { return static_cast<std::size_t>((key - 1) / static_cast<std::uint64_t>(kCars)); }
std::size_t car_of(std::uint64_t key) { return static_cast<std::size_t>((key - 1) % static_cast<std::uint64_t>(kCars)); }

double nearest_below(const Scene& scene, double x, double z, double ceiling) {
    double best = 1e9;
    for (const Viewer& v : scene.viewers) {
        if (v.at.y <= ceiling) {
            best = std::min(best, std::hypot(v.at.x - x, v.at.z - z));
        }
    }
    return best;
}

}  // namespace

void Guided::add_line(GuidedLine line, Stops& stops) {
    const std::size_t index = lines_.size();
    std::vector<int> ids;
    for (const StopPlace& place : line.stops) {
        ids.push_back(stops.add(place));
    }
    for (std::size_t run = 0; run < line.runs.size(); ++run) {
        Vehicle v;
        v.line = index;
        v.run = run;
        v.cars.resize(line.consists[line.runs[run].consist].cars.size());
        vehicles_.push_back(std::move(v));
    }
    bounds_.push_back(line.bounds());
    stop_ids_.push_back(std::move(ids));
    lines_.push_back(std::move(line));
}

void Guided::add_crossing(RoadCrossing crossing, std::size_t line) {
    if (arm_look_ == kNoLook) {
        arm_look_ = look_named(fleet_, "barrier arm");
        post_look_ = look_named(fleet_, "crossing post");
        lamp_looks_[0] = look_named(fleet_, "crossing lamp 0");
        lamp_looks_[1] = look_named(fleet_, "crossing lamp 1");
    }
    Gate gate;
    gate.crossing = crossing;
    gate.line = line;
    gates_.push_back(std::move(gate));
}

Duty::Now Guided::when(const Vehicle& v, double time) const {
    const Run& run = lines_[v.line].runs[v.run];
    return lines_[v.line].duties[run.duty].at(time + run.offset - v.delay);
}

Body Guided::body(const Vehicle& v, const Duty::Now& now, const Car& car) const {
    const Trip& trip = lines_[v.line].duties[lines_[v.line].runs[v.run].duty].trips[now.trip];
    Body b = body_on(trip.course.guide(), now.moment.at, trip.backwards, car.ahead, car.base, car.length, car.width);
    if (car.flipped) {
        b.along_x = -b.along_x;
        b.along_z = -b.along_z;
        b.pitch = -b.pitch;
    }
    if (car.attitude == Car::Attitude::level || car.attitude == Car::Attitude::steady) {
        b.pitch = 0;
    }
    if (car.attitude == Car::Attitude::steady) {
        b.along_x = 0;
        b.along_z = 1;
    }
    return b;
}

// Is there something on the line ahead, within the distance it needs to stop?
bool Guided::must_wait(const Scene& scene, const Vehicle& v) const {
    const GuidedLine& line = lines_[v.line];
    if (line.kind == LineKind::aircraft) {
        return false;
    }
    const Course& way = course(v);
    const double front = v.now.moment.at + consist(v).length() / 2;
    const double braking = v.speed * v.speed / (2 * line.motion.brake) + 7;
    const bool on_rails = line.kind != LineKind::ferry && line.kind != LineKind::river_boat;
    const double half = consist(v).cars.front().width / 2 + 0.5;
    if (on_rails) {
        for (const Gate& gate : gates_) {
            if (gate.line != v.line || !gate.blocked) {
                continue;
            }
            for (double s = 0; s < braking + gate.crossing.half_road; s += 2) {
                if (flat(way.guide().at(front + s), gate.crossing.at) < gate.crossing.half_road + 2) {
                    return true;
                }
            }
        }
    }
    if (!on_rails) {
        const Spot ahead = way.guide().at(front + braking / 2 + 4);
        for (const Ship& ship : scene.shipping.ships()) {
            const Body body = scene.shipping.body(ship);
            if (flat(body.middle, ahead) < (braking + body.length) / 2 + 6) {
                return true;
            }
        }
    }
    if (line.kind == LineKind::tram && !street_is_clear(scene, v, front, braking)) {
        return true;
    }
    for (double s = 1; s < braking; s += 1.5) {
        const Spot p = way.guide().at(front + s);
        for (const Viewer& player : scene.viewers) {
            if (on_rails && flat(player.at, p) < half && player.at.y > p.y - 1.5 && player.at.y < p.y + 3) {
                return true;
            }
        }
        for (const Vehicle& other : vehicles_) {
            const GuidedLine& its = lines_[other.line];
            if (&other == &v || !other.near || (other.line != v.line && (line.tracks == 0 || its.tracks != line.tracks))) {
                continue;
            }
            const Body here{p, 0, 1, 0, 2, 2};
            for (const Shown& shown : other.cars) {
                if (touch(shown.body, here, on_rails ? 0.2 : 6)) {
                    return true;
                }
            }
        }
    }
    return false;
}

// For trams: red lights ahead, and cars that stand on the rails.
bool Guided::street_is_clear(const Scene& scene, const Vehicle& v, double front, double braking) const {
    const Guide& guide = course(v).guide();
    const Spot nose = guide.at(front);
    const RegionKey region = region_of(nose.x, nose.z);
    if (scene.network.has(region)) {
        for (const int id : scene.network.junctions_in(region)) {
            const Junction& j = scene.network.junctions()[static_cast<std::size_t>(id)];
            if (!j.signals || flat(j.at, nose) > braking + 30) {
                continue;
            }
            const double wide = streets::half_road(j.boulevard_ns) + streets::stop_before, deep = streets::half_road(j.boulevard_ew) + streets::stop_before;
            const auto inside = [&](const Spot& p) { return std::abs(p.x - j.at.x) < wide && std::abs(p.z - j.at.z) < deep; };
            if (inside(nose)) {
                continue;  // it clears the crossing, whatever the lights say
            }
            // It must be able to cross before the lights change.
            for (double s = 1; s < braking; s += 1) {
                const Spot p = guide.at(front + s);
                if (inside(p)) {
                    const Spot q = guide.at(front + s + 2);
                    const bool north_south = std::abs(q.z - p.z) > std::abs(q.x - p.x);
                    if (lamp_for(j.phase(scene.time), north_south) != Lamp::green) {
                        return false;
                    }
                    break;
                }
            }
        }
    }
    for (const ::Vehicle& car : scene.traffic.vehicles()) {
        const Bodies bodies = scene.traffic.bodies(car);
        if (flat(bodies.vehicle.middle, nose) > braking + 25) {
            continue;
        }
        for (double s = 1; s < braking; s += 1.5) {
            const Spot p = guide.at(front + s), q = guide.at(front + s + 1);
            const double step = std::max(1e-6, flat(p, q));
            const Body here{p, (q.x - p.x) / step, (q.z - p.z) / step, 0, 1.5, consist(v).cars.front().width + 0.3};
            if (touch(bodies.vehicle, here) || (bodies.trailer && touch(*bodies.trailer, here))) {
                return false;
            }
        }
    }
    return true;
}

// Cars see the tram, wait behind its open doors, and are told by its bell.
void Guided::share_the_street(Scene& scene, Vehicle& v) {
    const Consist& all = consist(v);
    for (std::size_t i = 0; i < v.cars.size(); ++i) {
        const Body& b = v.cars[i].body;
        for (double s = -b.length / 2; s <= b.length / 2; s += 1) {
            for (const double out : {-0.8, 0.8}) {
                scene.obstacle({b.middle.x + b.along_x * s + b.along_z * out, b.middle.y, b.middle.z + b.along_z * s - b.along_x * out});
            }
        }
    }
    const GuidedLine& line = lines_[v.line];
    const Moment& m = v.now.moment;
    const bool at_stop = m.stands && m.stop >= 0 && m.left > kDoorsBefore && line.cars_wait[static_cast<std::size_t>(m.stop)];
    if (at_stop && v.closures.empty()) {
        // The lanes between it and the kerb, along the whole of it.
        const Guide& guide = course(v).guide();
        const double half = all.length() / 2;
        const Spot middle = guide.at(m.at), rear = guide.at(m.at - half), front = guide.at(m.at + half);
        const double ax = (front.x - rear.x) / (2 * half), az = (front.z - rear.z) / (2 * half);
        for (const Stretch& s : scene.network.stretches(region_of(middle.x, middle.z))) {
            if (flat(s.middle, middle) > 60) {
                continue;
            }
            const Lane& lane = scene.network.lanes()[static_cast<std::size_t>(s.lane)];
            double best = 1e9, where = 0;
            for (double t = lane.begin; t <= lane.end; t += 1) {
                if (const double off = flat(lane.path.at(t).at, middle); off < best) {
                    best = off;
                    where = t;
                }
            }
            const Pose pose = lane.path.at(where);
            const double right = (pose.at.x - middle.x) * -az + (pose.at.z - middle.z) * ax;
            constexpr double kWidest = 12;
            if (pose.along_x * ax + pose.along_z * az > 0.9 && right * kKerbSide > 1.5 && right * kKerbSide < kWidest && best < kWidest) {
                v.closures.push_back(scene.traffic.close_lane(s.lane, where - half - 1, where + half));
            }
        }
        if (v.closures.empty()) {
            v.closures.push_back(0);  // none here; do not look again
        }
    } else if (!at_stop && !v.closures.empty()) {
        for (const int closure : v.closures) {
            scene.traffic.reopen(closure);
        }
        v.closures.clear();
    }
    // Two strokes when it sets off, and one more when something is in its way.
    const Shown& cab = v.cars.front();
    const bool sets_off = m.stands && m.left < 0.6 && m.left >= 0.6 - scene.seconds;
    const bool blocked = !m.stands && v.rate < 0.5 && v.speed > 0.5;
    if (cab.id != 0 && scene.time >= v.bell && (sets_off || blocked)) {
        v.bell = scene.time + 6;
        heard_.push_back({"block.bell.use", cab.id, cab.body.middle, 0.8, 1.7});
        heard_.push_back({"block.bell.use", cab.id, cab.body.middle, 0.6, 1.9});
    }
}

void Guided::hide(Scene& scene, Shown& shown) {
    for (ThingId* id : {&shown.id, &shown.doors, &shown.rotor, &shown.badge, &shown.leaving}) {
        if (*id != 0) {
            scene.orders.remove.push_back(*id);
            *id = 0;
        }
    }
}

int Guided::side_of_stop(const StopPlace& place, const Body& body) {
    const Spot middle = place.at(0.5, 1);
    return (middle.x - body.middle.x) * body.along_z - (middle.z - body.middle.z) * body.along_x > 0 ? 1 : -1;
}

void Guided::show(Scene& scene, Vehicle& v) {
    const GuidedLine& line = lines_[v.line];
    const Consist& all = consist(v);
    const Moment& moment = v.now.moment;
    const bool out_of_sight = line.hidden_ends && moment.stands && moment.stop < 0;
    const bool flies = line.kind == LineKind::aircraft;
    for (std::size_t i = 0; i < v.cars.size(); ++i) {
        const Car& car = all.cars[i];
        Shown& shown = v.cars[i];
        if (shown.leaving != 0) {
            scene.orders.remove.push_back(shown.leaving);
            shown.leaving = 0;
        }
        const Body& b = shown.body;
        const double away = nearest_below(scene, b.middle.x, b.middle.z, line.ceiling);
        if (shown.id != 0 && (scene.lost(shown.id) || (shown.rotor != 0 && scene.lost(shown.rotor)) || (shown.badge != 0 && scene.lost(shown.badge)))) {
            hide(scene, shown);
            shown.again = scene.time + (v.ridden > 0 ? 0.2 : 2);
        }
        if (shown.doors != 0 && scene.lost(shown.doors)) {
            scene.orders.remove.push_back(shown.doors);
            shown.doors = 0;
        }
        if (shown.id != 0 && v.ridden == 0 && (away > kGone || out_of_sight)) {
            hide(scene, shown);
        }
        const auto wanted_lean = [&] {
            if (car.attitude != Car::Attitude::banks || v.speed < 8) {
                return 0.0;
            }
            constexpr double kPull = 10;
            return std::clamp(std::atan(v.speed * v.speed * course(v).guide().bend_at(moment.at, 9) / kPull) * kDegrees, -48.0, 48.0);
        }();
        shown.lean += std::clamp(wanted_lean - shown.lean, -kLeanRate * scene.seconds, kLeanRate * scene.seconds);
        // An aircraft takes its other form when it begins to lean, and its first one again when it is level.
        const bool sideways = car.sideways != kNoLook && (shown.sideways ? std::abs(shown.lean) > 0.6 || std::abs(wanted_lean) > 2 : std::abs(shown.lean) > 2.5);
        const float yaw = sideways ? yaw_of(-b.along_z, b.along_x) : yaw_of(b.along_x, b.along_z);
        const float pitch = static_cast<float>(sideways ? -shown.lean : b.pitch);
        const std::uint16_t look = sideways ? car.sideways : car.look;
        // A little too low for its floor on a slope is better than a jump: the model stands on its line.
        const Spot at = b.middle;
        if (shown.id == 0) {
            const bool may = away < kShown && !out_of_sight && scene.time >= shown.again && (flies || scene.is_built(at.x, at.z)) && (scene.may_appear(at) || line.ceiling < 1e8 || (flies && v.speed > 8));
            if (!may && !(v.ridden > 0 && scene.time >= shown.again)) {
                continue;
            }
            shown.id = scene.take_ids(1);
            shown.sideways = sideways;
            scene.orders.models.push_back({shown.id, look, at, yaw, pitch});
            if (car.badge != kNoLook) {
                shown.badge = scene.take_ids(1);
                scene.orders.models.push_back({shown.badge, car.badge, at, yaw, pitch});
            }
            if (car.rotor != kNoLook) {
                shown.rotor = scene.take_ids(1);
                scene.orders.models.push_back({shown.rotor, car.rotor, {at.x, at.y + car.rotor_y, at.z}, yaw, 0});
            }
        } else if (sideways != shown.sideways) {
            // It takes the place where the screen shows the old one, which is a step behind.
            shown.leaving = shown.id;
            shown.id = scene.take_ids(1);
            shown.sideways = sideways;
            scene.orders.models.push_back({shown.id, look, shown.sent, yaw, pitch});
            continue;
        } else if (std::abs(shown.sent.x - at.x) + std::abs(shown.sent.y - at.y) + std::abs(shown.sent.z - at.z) > 0.004 || std::abs(shown.yaw - yaw) > 0.05 || std::abs(shown.pitch - pitch) > 0.05) {
            scene.orders.steps.push_back({shown.id, at, yaw, pitch});
            if (shown.badge != 0) {
                scene.orders.steps.push_back({shown.badge, at, yaw, pitch});
            }
        }
        if (shown.rotor != 0 && !scene.lost(shown.rotor)) {
            constexpr double kSpin = 830;  // degrees a second; more than half a turn in a step would look as if it turned back
            scene.orders.steps.push_back({shown.rotor, {at.x, at.y + car.rotor_y, at.z}, static_cast<float>(std::remainder(scene.time * kSpin, 360)), 0});
        }
        shown.sent = at;
        shown.yaw = yaw;
        shown.pitch = pitch;

        const int side = car.flipped ? -v.open_side : v.open_side;
        const std::uint16_t doors = side > 0 ? car.open_left : side < 0 ? car.open_right : kNoLook;
        if (doors != kNoLook && shown.doors == 0) {
            shown.doors = scene.take_ids(1);
            scene.orders.models.push_back({shown.doors, doors, at, yaw, pitch});
        } else if (doors == kNoLook && shown.doors != 0) {
            scene.orders.remove.push_back(shown.doors);
            shown.doors = 0;
        }
    }
}

void Guided::run_gates(Scene& scene) {
    for (Gate& gate : gates_) {
        const RoadCrossing& c = gate.crossing;
        const double away = scene.nearest_viewer(c.at.x, c.at.z);
        const auto open_road = [&] {
            for (const int closure : gate.closures) {
                scene.traffic.reopen(closure);
            }
            gate.closures.clear();
        };
        if (away > kGone || !scene.is_built(c.at.x, c.at.z)) {
            open_road();
            for (ThingId* id : {&gate.arms[0], &gate.arms[1], &gate.posts[0], &gate.posts[1], &gate.lamps[0], &gate.lamps[1]}) {
                if (*id != 0) {
                    scene.orders.remove.push_back(*id);
                    *id = 0;
                }
            }
            gate.closed = gate.blocked = false;
            gate.shut = 0;
            continue;
        }
        const Body on_rails{c.at, c.along_x, c.along_z, 0, 2 * (c.half_rails - 1.2), 2 * c.half_road};
        gate.blocked = std::ranges::any_of(scene.traffic.vehicles(), [&](const ::Vehicle& road_vehicle) {
            if (road_vehicle.speed > 0.5) {
                return false;
            }
            const Bodies bodies = scene.traffic.bodies(road_vehicle);
            return touch(bodies.vehicle, on_rails) || (bodies.trailer && touch(*bodies.trailer, on_rails));
        });
        bool comes = false;
        for (const Vehicle& v : vehicles_) {
            if (v.line != gate.line) {
                continue;
            }
            const Course& way = course(v);
            const double half = consist(v).length() / 2 + c.half_road + 1;
            const Duty::Now soon = when(v, scene.time + kWarning);
            const double from = v.now.moment.at - half, to = (soon.trip == v.now.trip ? soon.moment.at : way.halts().back().at) + half;
            // The place on its way that is nearest to the crossing.
            if (flat(way.guide().at((from + to) / 2), c.at) > (to - from) / 2 + 20) {
                continue;
            }
            for (double s = from; s <= to && !comes; s += 2) {
                comes = flat(way.guide().at(s), c.at) < 6;
            }
        }
        if (comes && !gate.closed) {
            gate.closed = true;
            const RegionKey region = region_of(c.at.x, c.at.z);
            std::vector<int> done;
            for (const Stretch& s : scene.network.stretches(region)) {
                const Lane& lane = scene.network.lanes()[static_cast<std::size_t>(s.lane)];
                if (flat(s.middle, c.at) > 30 || std::ranges::find(done, s.lane) != done.end()) {
                    continue;
                }
                double best = 1e9, where = 0;
                for (double t = std::max(lane.begin, s.from - 30); t <= std::min(lane.end, s.to + 30); t += 0.5) {
                    if (const double off = flat(lane.path.at(t).at, c.at); off < best) {
                        best = off;
                        where = t;
                    }
                }
                const Pose pose = lane.path.at(where);
                if (best < c.half_road + 1 && std::abs(pose.along_x * c.along_x + pose.along_z * c.along_z) > 0.6 && std::abs(pose.at.y - c.at.y) < 3) {
                    gate.closures.push_back(scene.traffic.close_lane(s.lane, where - c.half_rails, where + c.half_rails));
                    done.push_back(s.lane);
                }
            }
            gate.shut = -kBarrierWaits / kBarrierTakes;
        } else if (!comes && gate.closed) {
            gate.closed = false;
            open_road();
        }
        const double before = gate.shut;
        gate.shut = gate.closed ? std::min(1.0, gate.shut + scene.seconds / kBarrierTakes) : std::max(0.0, gate.shut - scene.seconds / kBarrierTakes);
        const bool left_lamp = std::fmod(scene.time, 1.0) < 0.5;
        for (int side = 0; side < 2; ++side) {
            // At the kerb of those who come: an arm that reaches to the middle of the road.
            const double way = side == 0 ? 1 : -1, ax = c.along_x * way, az = c.along_z * way, kerb = kKerbSide * (c.half_road + 0.7);
            const Spot foot = c.bars ? (*c.bars)[static_cast<std::size_t>(side)].pivot : Spot{c.at.x - ax * (c.half_rails - 0.6) - az * kerb, c.at.y, c.at.z - az * (c.half_rails - 0.6) + ax * kerb};
            const double over_x = c.bars ? (*c.bars)[static_cast<std::size_t>(side)].across_x : az * kKerbSide, over_z = c.bars ? (*c.bars)[static_cast<std::size_t>(side)].across_z : -ax * kKerbSide;
            const auto ensure = [&](ThingId& id, std::uint16_t look, const Spot& at, float yaw, float pitch) {
                if (id != 0 && scene.lost(id)) {
                    scene.orders.remove.push_back(id);
                    id = 0;
                    return false;
                }
                if (id == 0 && away < kShown && std::fmod(scene.time, 1.0) < scene.seconds) {
                    id = scene.take_ids(1);
                    scene.orders.models.push_back({id, look, at, yaw, pitch});
                    return false;
                }
                return id != 0;
            };
            const Spot pivot{foot.x, foot.y + (c.bars ? 0 : 1.1), foot.z};
            const float across = yaw_of(over_x, over_z), pitch = static_cast<float>(lerp(kRaised, 0, clamp01(gate.shut)));
            if (!c.bars) {
                ensure(gate.posts[side], post_look_, {foot.x + over_x * 0.35, foot.y, foot.z + over_z * 0.35}, yaw_of(-ax, -az), 0);
            }
            if (ensure(gate.arms[side], arm_look_, pivot, across, pitch) && before != gate.shut) {
                scene.orders.steps.push_back({gate.arms[side], pivot, across, pitch});
            }
            // In front of the post, at the height of its lights.
            const Spot lamp_at = c.bars ? Spot{foot.x - ax * 0.55, foot.y - 1.2, foot.z - az * 0.55} : Spot{foot.x + over_x * 0.35, foot.y, foot.z + over_z * 0.35};
            ThingId& lamp = gate.lamps[side];
            if (side == 0 && gate.closed && gate.shut < 1 && lamp != 0 && std::fmod(scene.time, 0.5) < scene.seconds - 1e-9) {
                heard_.push_back({"block.note_block.bell", 0, lamp_at, 1.2, 1.2});
            }
            const bool changes = std::fmod(scene.time, 0.5) < scene.seconds - 1e-9;
            if (lamp != 0 && (changes || !gate.closed)) {
                scene.orders.remove.push_back(lamp);
                lamp = 0;
            }
            if (gate.closed && lamp == 0 && away < kShown) {
                lamp = scene.take_ids(1);
                scene.orders.models.push_back({lamp, lamp_looks_[left_lamp ? 0 : 1], lamp_at, yaw_of(-ax, -az), 0});
            }
        }
    }
}

void Guided::step(Scene& scene, const Stops& stops, std::vector<Berth>& berths) {
    heard_.clear();
    std::vector<bool> line_near;
    for (std::size_t i = 0; i < lines_.size(); ++i) {
        const auto& b = bounds_[i];
        line_near.push_back(std::ranges::any_of(scene.viewers, [&](const Viewer& v) {
            return v.at.y <= lines_[i].ceiling && v.at.x > b.x0 - kGone && v.at.x < b.x1 + kGone && v.at.z > b.z0 - kGone && v.at.z < b.z1 + kGone;
        }));
    }
    for (Vehicle& v : vehicles_) {
        const GuidedLine& line = lines_[v.line];
        const auto forget = [&] {
            for (Shown& shown : v.cars) {
                hide(scene, shown);
            }
            for (const int closure : v.closures) {
                scene.traffic.reopen(closure);
            }
            v.closures.clear();
            v.near = false;
            v.delay = 0;
            v.rate = 1;
            v.speed = 0;
            v.open_side = 0;
        };
        if (!line_near[v.line] && v.ridden == 0) {
            if (v.near) {
                forget();
            }
            continue;
        }
        const bool was_near = v.near;
        Duty::Now now = when(v, scene.time);
        if (was_near) {
            // It keeps to its timetable, unless something is in its way. Then it makes up for the delay bit by bit.
            const bool wait = must_wait(scene, v);
            const bool in_traffic = line.kind == LineKind::tram;
            const double catch_up = in_traffic ? 1.17 : 1.06, hurried_stop = in_traffic ? 2.6 : 1.8;
            const double catching_up = v.delay > 0.05 ? (now.moment.stands && now.moment.left > 5 ? hurried_stop : catch_up) : 1;
            const double goal = wait ? 0 : catching_up;
            const double ease = line.motion.brake * scene.seconds / std::max(now.moment.speed, 1.5);
            v.rate = now.moment.stands ? goal : v.rate + std::clamp(goal - v.rate, -ease, ease);
            v.delay = std::max(0.0, v.delay + (1 - v.rate) * scene.seconds);
            now = when(v, scene.time);
        }
        v.now = now;
        v.speed = now.moment.speed * v.rate;
        const Consist& all = consist(v);
        double nearest = 1e9;
        for (std::size_t i = 0; i < v.cars.size(); ++i) {
            v.cars[i].body = body(v, now, all.cars[i]);
            nearest = std::min(nearest, nearest_below(scene, v.cars[i].body.middle.x, v.cars[i].body.middle.z, line.ceiling));
        }
        if (nearest > kGone + 30 && v.ridden == 0) {
            if (was_near) {
                forget();
                v.now = when(v, scene.time);
            }
            continue;
        }
        v.near = true;
        const Moment& m = now.moment;
        const bool open = m.stands && m.stop >= 0 && line.runs[v.run].carries_people && m.since > kDoorsAfter && m.left > kDoorsBefore;
        if (open) {
            const int stop = stop_ids_[v.line][static_cast<std::size_t>(m.stop)];
            v.open_side = side_of_stop(stops.place(stop), v.cars.front().body) * (all.cars.front().flipped ? -1 : 1);
            v.open_since = m.since - kDoorsAfter;
            v.open_left = m.left - kDoorsBefore;
            Berth berth{stop, {}, v.open_since, v.open_left, key_of(static_cast<std::size_t>(&v - vehicles_.data()), 0)};
            for (std::size_t i = 0; i < v.cars.size(); ++i) {
                const Body& b = v.cars[i].body;
                for (const double door : all.cars[i].doors) {
                    const double out = v.open_side * (all.cars[i].flipped ? -1 : 1) * (all.cars[i].width / 2 + 0.7);
                    berth.doors.push_back({b.middle.x + b.along_x * door + b.along_z * out, stops.place(stop).from.y, b.middle.z + b.along_z * door - b.along_x * out});
                }
            }
            berths.push_back(std::move(berth));
        } else {
            v.open_side = 0;
        }
        if (line.kind == LineKind::tram) {
            share_the_street(scene, v);
        }
        show(scene, v);
    }
    std::vector<Body> ferries;
    for (const Vehicle& v : vehicles_) {
        if (v.near && (lines_[v.line].kind == LineKind::ferry || lines_[v.line].kind == LineKind::river_boat)) {
            ferries.push_back(v.cars.front().body);
        }
    }
    scene.shipping.set_ferries(std::move(ferries));
    run_gates(scene);
}

std::optional<std::uint64_t> Guided::find(ThingId thing) const {
    for (std::size_t i = 0; i < vehicles_.size(); ++i) {
        for (std::size_t k = 0; k < vehicles_[i].cars.size(); ++k) {
            const Shown& shown = vehicles_[i].cars[k];
            if (thing != 0 && (shown.id == thing || shown.doors == thing || shown.rotor == thing || shown.leaving == thing)) {
                return key_of(i, k);
            }
        }
    }
    return std::nullopt;
}

std::optional<std::uint64_t> Guided::open_door_near(const Spot& at, double reach) const {
    std::optional<std::uint64_t> best;
    for (std::size_t i = 0; i < vehicles_.size(); ++i) {
        const Vehicle& v = vehicles_[i];
        if (!v.near || v.open_side == 0) {
            continue;
        }
        for (std::size_t k = 0; k < v.cars.size(); ++k) {
            const Body& b = v.cars[k].body;
            const Car& car = consist(v).cars[k];
            for (const double door : car.doors) {
                const double out = v.open_side * (car.flipped ? -1 : 1) * car.width / 2;
                const double away = std::hypot(b.middle.x + b.along_x * door + b.along_z * out - at.x, b.middle.z + b.along_z * door - b.along_x * out - at.z);
                if (away < reach && std::abs(at.y - b.middle.y - car.floor) < 4) {
                    reach = away;
                    best = key_of(i, k);
                }
            }
        }
    }
    return best;
}

std::optional<Carriage> Guided::carriage(std::uint64_t key) const {
    if (key == 0 || vehicle_of(key) >= vehicles_.size() || car_of(key) >= vehicles_[vehicle_of(key)].cars.size()) {
        return std::nullopt;
    }
    const Vehicle& v = vehicles_[vehicle_of(key)];
    if (!v.near) {
        return std::nullopt;
    }
    const Body& b = v.cars[car_of(key)].body;
    Carriage c{b.middle, b.along_x, b.along_z, b.pitch, &consist(v).cars[car_of(key)].seats, -1, 0, 0, v.speed, vehicle_of(key)};
    if (v.open_side != 0) {
        c.stop = stop_ids_[v.line][static_cast<std::size_t>(v.now.moment.stop)];
        c.since = v.open_since;
        c.left = v.open_left;
    }
    return c;
}

std::vector<std::uint64_t> Guided::all_carriages() const {
    std::vector<std::uint64_t> keys;
    for (std::size_t i = 0; i < vehicles_.size(); ++i) {
        for (std::size_t k = 0; vehicles_[i].near && k < vehicles_[i].cars.size(); ++k) {
            if (vehicles_[i].cars[k].id != 0) {
                keys.push_back(key_of(i, k));
            }
        }
    }
    return keys;
}

void Guided::set_ridden(std::uint64_t key, bool ridden) {
    if (key != 0 && vehicle_of(key) < vehicles_.size()) {
        vehicles_[vehicle_of(key)].ridden += ridden ? 1 : -1;
    }
}

std::vector<Guided::Moving> Guided::moving() const {
    std::vector<Moving> all;
    for (const Vehicle& v : vehicles_) {
        if (v.near) {
            Moving m{&lines_[v.line], v.run, v.now, v.delay, {}};
            for (const Shown& shown : v.cars) {
                m.cars.push_back(shown.body);
            }
            all.push_back(std::move(m));
        }
    }
    return all;
}

std::string Guided::summary() const {
    int trains = 0, boats = 0, aircraft = 0;
    for (const Vehicle& v : vehicles_) {
        if (std::ranges::any_of(v.cars, [](const Shown& s) { return s.id != 0; })) {
            const LineKind kind = lines_[v.line].kind;
            ++(kind == LineKind::aircraft ? aircraft : kind == LineKind::ferry || kind == LineKind::river_boat ? boats : trains);
        }
    }
    return trains + boats + aircraft == 0 ? "" : std::format("{} trains and trams, {} ferries, {} aircraft", trains, boats, aircraft);
}

}  // namespace transit

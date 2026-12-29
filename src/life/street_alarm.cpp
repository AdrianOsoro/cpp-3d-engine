#include "life/street_alarm.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string_view>

#include "life/network.hpp"
#include "life/traffic.hpp"
#include "life/vehicles.hpp"

namespace {

constexpr double kFirst = 60, kSeldom = 200, kOften = 420;  // seconds between two of them
constexpr double kFrom = 66, kTo = 112;
constexpr double kPast = 22, kLongest = 100;

// Where the lamps are on its roof.
struct Hurry {
    std::string_view kind;
    double y, z;
};
constexpr std::array<Hurry, 4> kHurries{{{"ambulance", 2.38, 1.07}, {"police car", 1.7, -0.37}, {"fire engine", 2.82, 3.1}, {"police car", 1.7, -0.37}}};

double flat(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

}  // namespace

// The light glides from one side of the roof to the other and back.
void StreetAlarm::shine(Scene& scene, bool is_new) {
    const Vehicle* v = scene.traffic.find(id_);
    if (v == nullptr) {
        return;
    }
    const Body b = scene.traffic.bodies(*v).vehicle;
    const Hurry& how = kHurries[sort_];
    const double side = std::fmod(scene.time, 0.6) < 0.3 ? 0.45 : -0.45, climb = -std::tan(b.pitch * std::numbers::pi / 180);
    const Spot at{b.middle.x + b.along_x * how.z + b.along_z * side, b.middle.y + how.y + climb * how.z, b.middle.z + b.along_z * how.z - b.along_x * side};
    const float yaw = yaw_of(b.along_x, b.along_z);
    if (is_new) {
        light_ = scene.take_ids(1);
        const auto model = std::ranges::find(scene.fleet.models, "blue light", &Model::name) - scene.fleet.models.begin();
        scene.orders.models.push_back({light_, static_cast<std::uint16_t>(model), at, yaw, 0});
    } else {
        scene.orders.steps.push_back({light_, at, yaw, 0});
    }
}

void StreetAlarm::set_out(Scene& scene) {
    const Viewer& viewer = scene.viewers[static_cast<std::size_t>(rng_.pick(0, static_cast<int>(scene.viewers.size()) - 1))];
    sort_ = static_cast<std::size_t>(rng_.pick(0, static_cast<int>(kHurries.size()) - 1));
    const auto kind = std::ranges::find(scene.fleet.kinds, kHurries[sort_].kind, &VehicleKind::name);
    std::vector<const Stretch*> far, near;
    const RegionKey low = region_of(viewer.at.x - kTo, viewer.at.z - kTo), high = region_of(viewer.at.x + kTo, viewer.at.z + kTo);
    for (int rx = low.first; rx <= high.first; ++rx) {
        for (int rz = low.second; rz <= high.second; ++rz) {
            for (const Stretch& s : scene.network.stretches({rx, rz})) {
                const Lane& lane = scene.network.lanes()[static_cast<std::size_t>(s.lane)];
                if (!kind->uses(lane.way) || lane.leads_nowhere) {
                    continue;
                }
                const double away = flat(s.middle, viewer.at);
                if (away < 30) {
                    near.push_back(&s);
                } else if (away > kFrom && away < kTo) {
                    far.push_back(&s);
                }
            }
        }
    }
    if (far.empty() || near.empty()) {
        return;
    }
    const Stretch& s = *rng_.of(far);
    const Path& path = scene.network.lanes()[static_cast<std::size_t>(s.lane)].path;
    const Spot front = path.at(s.to).at, rear = path.at(s.to - kind->length).at;
    if (!scene.may_appear(front) || !scene.may_appear(rear) || !scene.is_built(front.x, front.z) || !scene.is_built(rear.x, rear.z)) {
        return;
    }
    const auto id = scene.add_vehicle(s.lane, s.to, kHurries[sort_].kind);
    if (!id) {
        return;
    }
    id_ = *id;
    since_ = scene.time;
    passed_ = false;
    goal_ = rng_.of(near)->middle;
    scene.traffic.set_urgent(id_, true);
    scene.traffic.send_to(id_, goal_);
    shine(scene, true);
    ++runs_;
}

void StreetAlarm::step(Scene& scene) {
    if (id_ == 0) {
        next_ = next_ < 0 ? scene.time + rng_.range(kFirst, 2 * kFirst) : next_;
        if (scene.time >= next_ && !scene.viewers.empty()) {
            next_ = scene.time + 1;  // if there is no place for it, soon again
            set_out(scene);
        }
        return;
    }
    const Vehicle* v = scene.traffic.find(id_);
    const bool over = scene.time - since_ > kLongest;
    if (v == nullptr || over || scene.lost(light_)) {
        if (v != nullptr) {  // it has arrived somewhere, and drives home like everybody else
            scene.traffic.set_urgent(id_, false);
            scene.traffic.send_to(id_, std::nullopt);
        }
        scene.orders.remove.push_back(light_);
        id_ = light_ = 0;
        next_ = scene.time + rng_.range(kSeldom, kOften);
        return;
    }
    const Spot at = scene.traffic.bodies(*v).vehicle.middle;
    if (!passed_ && flat(at, goal_) < kPast) {
        passed_ = true;
        constexpr double kFar = 400;
        const Body b = scene.traffic.bodies(*v).vehicle;
        scene.traffic.send_to(id_, Spot{at.x + b.along_x * kFar, at.y, at.z + b.along_z * kFar});
    }
    shine(scene, false);
}

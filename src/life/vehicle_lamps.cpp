#include "life/vehicle_lamps.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <set>

#include "life/network.hpp"

namespace {

constexpr double kNear = 64, kGone = 76;   // blocks from a player; between the two, lamps that burn stay on
constexpr double kNearForDetail = 36;      // for front wheels, which are small
constexpr int kMostThings = 160;
constexpr double kDusk = 18.2, kDawn = 6.2;
constexpr double kBrakesHard = 1.2;        // blocks a second, each second
constexpr double kBrakeLampsStay = 0.5;    // seconds
constexpr double kSignalsFrom = 24;        // blocks before a junction
constexpr double kBend = 30;               // degrees; less is driving straight on
constexpr double kBlink = 0.5, kFlash = 0.4;  // seconds for each half
constexpr double kTightBend = 26;          // radius for which the front wheels visibly turn

bool first_half(double time, double half) { return std::fmod(time, 2 * half) < half; }

// Above 0 if a lane bends to the left.
double leftwards(const Lane& turn) {
    const Pose from = turn.path.at(turn.begin), to = turn.path.at(turn.end);
    return from.along_z * to.along_x - from.along_x * to.along_z;
}

}  // namespace

void VehicleLamps::take_off(Scene& scene, Overlay& overlay) {
    for (ThingId& id : overlay.things) {
        if (id != 0) {
            scene.orders.remove.push_back(id);
            id = 0;
            --things_;
        }
    }
    overlay.placed = false;
}

void VehicleLamps::lay(Scene& scene, Overlay& overlay, const Wanted& wanted, const Place& now) {
    const bool moved = overlay.placed && std::hypot(now.at.x - overlay.last.at.x, now.at.z - overlay.last.at.z) >= 0.004;
    // The vehicle is still gliding here from where it was, so what is laid over it starts there too.
    const Place start = overlay.placed ? overlay.last : now;
    for (std::size_t i = 0; i < wanted.size(); ++i) {
        ThingId& id = overlay.things[i];
        if (id != 0 && scene.lost(id)) {
            id = 0;
            --things_;
        }
        if (id != 0 && wanted[i] == kNoModel) {
            scene.orders.remove.push_back(id);
            id = 0;
            --things_;
        } else if (id == 0 && wanted[i] != kNoModel && things_ < kMostThings) {
            id = scene.take_ids(1);
            ++things_;
            scene.orders.models.push_back({id, wanted[i], start.at, start.yaw, start.pitch});
        }
        if (id != 0 && moved) {
            scene.orders.steps.push_back({id, now.at, now.yaw, now.pitch});
        }
    }
    if (moved || !overlay.placed) {
        overlay.last = now;
    }
    overlay.placed = true;
}

void VehicleLamps::step(Scene& scene) {
    const bool dark = scene.hour < kDawn || scene.hour > kDusk || scene.raining;
    std::set<ThingId> here;
    for (const Vehicle& v : scene.traffic.vehicles()) {
        const Bodies bodies = scene.traffic.bodies(v);
        const Body& b = bodies.vehicle;
        const double away = scene.nearest_viewer(b.middle.x, b.middle.z);
        const auto known = dressed_.find(v.id);
        if (away > (known == dressed_.end() ? kNear : kGone)) {
            continue;
        }
        const VehicleKind& kind = scene.fleet.kinds[static_cast<std::size_t>(v.kind)];
        if (kind.looks.empty()) {
            continue;
        }
        here.insert(v.id);
        Dressed& d = dressed_.try_emplace(v.id, Dressed{{}, {}, v.speed, 0}).first->second;

        if (v.speed < d.speed - kBrakesHard * scene.seconds || (v.speed < 0.05 && !v.held)) {
            d.brakes_until = scene.time + kBrakeLampsStay;
        }
        d.speed = v.speed;

        // The bend it is in or comes to.
        const std::vector<Lane>& lanes = scene.network.lanes();
        const Lane& lane = lanes[static_cast<std::size_t>(v.lanes.back())];
        const Lane* turn = lane.is_turn() ? &lane : v.next_turn >= 0 && lane.end - v.front < kSignalsFrom ? &lanes[static_cast<std::size_t>(v.next_turn)] : nullptr;
        const double side = turn != nullptr && turn->bend > kBend ? leftwards(*turn) : 0;

        std::array<bool, kShows> on{};
        const auto show = [&](Show s, bool is_on) { on[static_cast<std::size_t>(s)] = is_on; };
        show(Show::night_lights, dark);
        show(Show::brake_lights, scene.time < d.brakes_until);
        show(Show::left_signal, side > 0 && first_half(scene.time, kBlink));
        show(Show::right_signal, side < 0 && first_half(scene.time, kBlink));
        // A beacon has only one half, so it blinks.
        show(Show::flash_a, v.urgent && first_half(scene.time, kFlash));
        show(Show::flash_b, v.urgent && !first_half(scene.time, kFlash));
        const bool steers = lane.is_turn() && lane.radius < kTightBend && away < kNearForDetail;
        show(Show::wheels_left, steers && side > 0);
        show(Show::wheels_right, steers && side < 0);

        const auto wanted = [&](const Shows& shows) {
            Wanted out;
            for (std::size_t i = 0; i < kShows; ++i) {
                out[i] = on[i] ? shows.models[i] : kNoModel;
            }
            out[kDoors] = kNoModel;
            return out;
        };
        Wanted front = wanted(kind.shows);
        if (v.held && v.speed < 0.05 && !kind.open_doors.empty()) {
            const auto look = static_cast<std::size_t>(std::ranges::find(kind.looks, v.look) - kind.looks.begin());
            front[kDoors] = kind.open_doors[std::min(look, kind.open_doors.size() - 1)];
        }
        lay(scene, d.vehicle, front, {model_place(kind, b), yaw_of(b.along_x, b.along_z), static_cast<float>(b.pitch)});
        if (bodies.trailer) {
            const Body& t = *bodies.trailer;
            lay(scene, d.trailer, wanted(kind.trailer_shows), {t.middle, yaw_of(t.along_x, t.along_z), static_cast<float>(t.pitch)});
        }
    }
    for (auto it = dressed_.begin(); it != dressed_.end();) {
        if (here.contains(it->first)) {
            ++it;
        } else {
            take_off(scene, it->second.vehicle);
            take_off(scene, it->second.trailer);
            it = dressed_.erase(it);
        }
    }
}

std::string VehicleLamps::summary() const { return things_ == 0 ? std::string() : std::format("{} lamps lit", things_); }

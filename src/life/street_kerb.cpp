#include "life/street_kerb.hpp"

#include <algorithm>
#include <cmath>

#include "life/network.hpp"
#include "life/traffic.hpp"
#include "life/vehicles.hpp"

namespace {

constexpr double kFromJunction = 20;   // blocks of free lane before and behind
constexpr double kSeen = 100;          // farther from everyone it only drives
constexpr double kTracks = 7;          // from its lane to the nearest track

bool beside_tracks(const Network& network, const Spot& at) {
    const RegionKey low = region_of(at.x - 20, at.z - 20), high = region_of(at.x + 20, at.z + 20);
    for (int rx = low.first; rx <= high.first; ++rx) {
        for (int rz = low.second; rz <= high.second; ++rz) {
            for (const Stretch& s : network.stretches({rx, rz})) {
                const Lane& lane = network.lanes()[static_cast<std::size_t>(s.lane)];
                if (lane.way != Way::tram || std::hypot(s.middle.x - at.x, s.middle.z - at.z) > s.to - s.from + 20) {
                    continue;
                }
                for (double t = s.from; t <= s.to; t += 1.5) {
                    const Spot p = lane.path.at(t).at;
                    if (std::hypot(p.x - at.x, p.z - at.z) < kTracks) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

}  // namespace

void StreetKerb::step(Scene& scene) {
    if (held_ != 0) {
        const Vehicle* v = scene.traffic.find(held_);
        const Spot at = v == nullptr ? Spot{} : scene.traffic.bodies(*v).vehicle.middle;
        if (v == nullptr) {
            held_ = 0;
        } else if (scene.time >= until_ || scene.nearest_viewer(at.x, at.z) > kSeen) {
            scene.traffic.hold(held_, false);
            next_[held_] = scene.time + rng_.range(25, 60);
            held_ = 0;
        }
        return;
    }
    constexpr long kLook = 5;
    if (steps_++ % kLook != 0) {
        return;
    }
    std::erase_if(next_, [&](const auto& entry) { return scene.traffic.find(entry.first) == nullptr; });
    for (const Vehicle& v : scene.traffic.vehicles()) {
        const std::string& kind = scene.fleet.kinds[static_cast<std::size_t>(v.kind)].name;
        if (kind != "rubbish truck" && kind != "parcel van") {
            continue;
        }
        const auto [mine, is_new] = next_.try_emplace(v.id, scene.time + rng_.range(3, 15));
        const Lane& lane = scene.network.lanes()[static_cast<std::size_t>(v.lanes.back())];
        const Spot at = scene.traffic.bodies(v).vehicle.middle;
        if (scene.time < mine->second || v.urgent || v.gives_way || v.speed < 1 || lane.is_turn() || lane.way != Way::street || !lane.stops.empty() || v.front < lane.begin + kFromJunction || v.front > lane.end - kFromJunction ||
            scene.nearest_viewer(at.x, at.z) > kSeen || beside_tracks(scene.network, at)) {
            continue;
        }
        held_ = v.id;
        until_ = scene.time + rng_.range(6, 15);
        scene.traffic.hold(v.id, true);
        ++stops_;
        return;
    }
}

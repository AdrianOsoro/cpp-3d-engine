#include "life/riders.hpp"

#include <algorithm>
#include <cmath>

#include "life/traffic.hpp"

namespace transit {

namespace {

constexpr double kDoorReach = 5;    // from here a player who clicks into the air still gets on
constexpr double kStepIn = 4;       // and never more than this far from the vehicle itself

Spot seat_at(const Carriage& c, const Spot& seat) {
    // Up and down with the vehicle: the seats at its ends rise and sink most.
    const double rise = -std::tan(c.pitch * 3.14159265358979 / 180) * seat.z;
    return {c.at.x + c.along_z * seat.x + c.along_x * seat.z, c.at.y + seat.y + rise, c.at.z - c.along_x * seat.x + c.along_z * seat.z};
}

}  // namespace

void Riders::set_down(Scene& scene, const std::string& player, const Rider& rider, const Stops& stops, int stop) {
    if (stop < 0) {
        return;
    }
    // Beside the vehicle, at the nearest place of the strip.
    const StopPlace& place = stops.place(stop);
    const double dx = place.to.x - place.from.x, dz = place.to.z - place.from.z, length = std::max(1e-6, dx * dx + dz * dz);
    const double along = std::clamp(((rider.at.x - place.from.x) * dx + (rider.at.z - place.from.z) * dz) / length, 0.05, 0.95);
    scene.orders.set_downs.push_back({player, place.at(along, std::min(0.5, place.depth / 2)), yaw_of(place.away_x, place.away_z)});
}

void Riders::step(Scene& scene, Guided& guided, const Buses& buses, const Stops& stops) {
    const auto carriage = [&](std::uint64_t key) { return Buses::owns(key) ? buses.carriage(key) : guided.carriage(key); };
    const auto leave = [&](std::map<std::string, Rider>::iterator rider) {
        scene.orders.remove.push_back(rider->second.seat);
        if (!Buses::owns(rider->second.key)) {
            guided.set_ridden(rider->second.key, false);
        }
        return riders_.erase(rider);
    };

    for (const Boarding& wish : scene.boardings) {
        const auto rider = riders_.find(wish.player);
        const auto player = std::ranges::find(scene.viewers, wish.player, &Viewer::name);
        if (rider != riders_.end()) {
            const auto c = carriage(rider->second.key);
            if (!wish.off) {
                rider->second.gets_off = false;  // stays on for one more stop
            } else if (c && c->stop >= 0) {
                set_down(scene, wish.player, rider->second, stops, c->stop);
                leave(rider);
            } else if (c) {
                // Nobody gets off between two stops: back into the seat.
                scene.orders.seats.push_back({wish.player, rider->second.seat});
            }
            continue;
        }
        if (wish.off || player == scene.viewers.end()) {
            continue;
        }
        std::optional<std::uint64_t> key;
        if (wish.thing != 0) {
            key = guided.find(wish.thing);
            key = key ? key : buses.find(scene, wish.thing);
        } else {
            key = guided.open_door_near(player->at, kDoorReach);
            key = key ? key : buses.open_door_near(player->at, kDoorReach);
        }
        const auto c = key ? carriage(*key) : std::nullopt;
        if (!c || c->stop < 0 || c->seats == nullptr || c->seats->empty()) {
            continue;  // the doors are closed
        }
        Rider r{*key};
        double nearest = 1e9;
        for (std::size_t i = 0; i < c->seats->size(); ++i) {
            const Spot at = seat_at(*c, (*c->seats)[i]);
            const double away = std::hypot(at.x - player->at.x, at.z - player->at.z);
            const bool taken = std::ranges::any_of(riders_, [&](const auto& other) { return other.second.key == *key && other.second.place == i; });
            if (!taken && away < nearest) {
                nearest = away;
                r.place = i;
                r.at = at;
            }
        }
        if (nearest > kStepIn + 12) {
            continue;
        }
        r.got_on = c->stop;
        r.seat = scene.take_ids(1);
        scene.orders.models.push_back({r.seat, look_named(scene.fleet, "seat"), r.at, yaw_of(c->along_x, c->along_z), 0});
        scene.orders.seats.push_back({wish.player, r.seat});
        if (!Buses::owns(*key)) {
            guided.set_ridden(*key, true);
        }
        riders_.emplace(wish.player, r);
    }

    for (auto it = riders_.begin(); it != riders_.end();) {
        Rider& r = it->second;
        const auto c = carriage(r.key);
        const bool here = std::ranges::find(scene.viewers, it->first, &Viewer::name) != scene.viewers.end();
        if (!c || !here) {
            if (here) {
                // The vehicle is gone, which should not happen. They land where it was.
                scene.orders.set_downs.push_back({it->first, r.at, 0});
            }
            it = leave(it);
            continue;
        }
        if (scene.lost(r.seat)) {
            r.seat = scene.take_ids(1);
            r.at = seat_at(*c, (*c->seats)[r.place]);
            scene.orders.models.push_back({r.seat, look_named(scene.fleet, "seat"), r.at, yaw_of(c->along_x, c->along_z), 0});
            scene.orders.seats.push_back({it->first, r.seat});
        }
        r.moved = r.moved || c->stop < 0;
        if (r.moved && c->stop >= 0) {
            if (r.gets_off) {
                set_down(scene, it->first, r, stops, c->stop);
                it = leave(it);
                continue;
            }
            r.gets_off = true;
            r.moved = false;
        }
        const Spot at = seat_at(*c, (*c->seats)[r.place]);
        if (std::abs(at.x - r.at.x) + std::abs(at.y - r.at.y) + std::abs(at.z - r.at.z) > 0.002) {
            r.at = at;
            scene.orders.steps.push_back({r.seat, at, yaw_of(c->along_x, c->along_z), 0});
        }
        ++it;
    }
}

}  // namespace transit

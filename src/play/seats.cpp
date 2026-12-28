#include "play/seats.hpp"

#include <algorithm>
#include <cmath>

namespace play {

bool Seats::sit(const std::string& player, Sitter sitter, const Spot& refuge, PlayOrders& orders) {
    if (sitters_.contains(player)) {
        return false;
    }
    orders.models.push_back({sitter.seat, model_, sitter.at, sitter.yaw, 0});
    orders.seats.push_back({player, sitter.seat, refuge});
    sitters_.emplace(player, sitter);
    return true;
}

void Seats::move(const std::string& player, const Spot& to, float yaw, PlayOrders& orders) {
    Sitter& s = sitters_.at(player);
    if (std::hypot(to.x - s.at.x, to.y - s.at.y, to.z - s.at.z) < 0.002 && std::abs(yaw - s.yaw) < 0.05F) {
        return;
    }
    s.at = to;
    s.yaw = yaw;
    const Step step{s.seat, to, yaw, 0};
    if (std::ranges::contains(orders.models, s.seat, &SpawnModel::id)) {
        // It is only made in this very message.
        std::ranges::find(orders.models, s.seat, &SpawnModel::id)->at = to;
        return;
    }
    (s.carrier == Carrier::traffic ? slow_steps_ : orders.steps).push_back(step);
}

void Seats::refuge(const std::string& player, const Spot& refuge, PlayOrders& orders) {
    orders.seats.push_back({player, sitters_.at(player).seat, refuge});
}

void Seats::stand_up(const std::string& player, const Spot& at, float yaw, PlayOrders& orders) {
    orders.set_downs.push_back({player, at, yaw});
    vacate(player, orders);
}

void Seats::vacate(const std::string& player, PlayOrders& orders) {
    const auto found = sitters_.find(player);
    if (found == sitters_.end()) {
        return;
    }
    const ThingId seat = found->second.seat;
    std::erase_if(orders.seats, [&](const Seating& s) { return s.on == seat; });
    std::erase_if(orders.steps, [&](const Step& s) { return s.id == seat; });
    std::erase_if(slow_steps_, [&](const Step& s) { return s.id == seat; });
    if (std::erase_if(orders.models, [&](const SpawnModel& m) { return m.id == seat; }) == 0) {
        orders.remove.push_back(seat);
    }
    sitters_.erase(found);
}

const Sitter* Seats::find(const std::string& player) const {
    const auto found = sitters_.find(player);
    return found == sitters_.end() ? nullptr : &found->second;
}

bool Seats::is_taken(Carrier carrier, ThingId on, std::size_t place) const {
    return std::ranges::any_of(sitters_, [&](const auto& entry) { return entry.second.carrier == carrier && entry.second.on == on && entry.second.place == place; });
}

int Seats::count(Carrier carrier, ThingId on) const {
    return static_cast<int>(std::ranges::count_if(sitters_, [&](const auto& entry) { return entry.second.carrier == carrier && entry.second.on == on; }));
}

std::vector<std::string> Seats::on(Carrier carrier, ThingId on) const {
    std::vector<std::string> players;
    for (const auto& [player, s] : sitters_) {
        if (s.carrier == carrier && s.on == on) {
            players.push_back(player);
        }
    }
    return players;
}

}  // namespace play

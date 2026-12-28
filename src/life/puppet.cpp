#include "life/puppet.hpp"

#include <algorithm>
#include <cmath>

#include "life/traffic.hpp"

namespace pets {

namespace {

constexpr double kStill = 0.004;       // less is not worth a message
constexpr double kFacesItsWay = 0.03;  // in one step; slower than this it looks where it likes
constexpr float kTurn = 40;            // degrees in one step

float towards(float from, float to) {
    const float turn = std::remainder(to - from, 360.0F);
    return std::remainder(from + std::clamp(turn, -kTurn, kTurn), 360.0F);
}

}  // namespace

double distance(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

void Puppet::appear(const std::string& type, const std::string& options, Orders& orders) const { orders.mobs.push_back({id, type, Mind::none, options, at, yaw}); }

bool Puppet::go(const Spot& goal, double most, float rest_yaw, float look, Orders& orders) {
    const double away = distance(goal, at), t = away <= most ? 1 : most / away;
    const Spot next{at.x + (goal.x - at.x) * t, at.y + (goal.y - at.y) * t, at.z + (goal.z - at.z) * t};
    const double moved = distance(next, at);
    const float yaw_now = towards(yaw, moved > kFacesItsWay ? yaw_of((next.x - at.x) / moved, (next.z - at.z) / moved) : rest_yaw);
    const float pitch_now = t < 1 ? 0 : look;
    if (moved > kStill || std::abs(next.y - at.y) > kStill || std::abs(std::remainder(yaw_now - yaw, 360.0F)) > 1 || pitch_now != pitch) {
        at = next;
        yaw = yaw_now;
        pitch = pitch_now;
        orders.steps.push_back({id, at, yaw, pitch});
    }
    return t >= 1;
}

void Puppet::turn_to(float to, float look, Orders& orders) { go(at, 1, to, look, orders); }

void Puppet::hold(Posture how, ThingId by, Orders& orders) {
    if (how != posture || by != holder) {
        posture = how;
        holder = by;
        orders.pets.push_back({id, how, by});
    }
}

}  // namespace pets

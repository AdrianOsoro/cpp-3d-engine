#include "life/ships.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "life/places.hpp"

namespace {

constexpr double kSurface = sea_level + 0.9;
constexpr double kTurnRate = 0.22;       // radians a second
constexpr double kBetweenShips = 3, kFromFerries = 14;
constexpr double kSmallDraught = 3, kLargeDraught = 6;

}  // namespace

Shipping::Shipping(const Network& network, const Fleet& fleet, std::uint64_t seed) : network_(network), fleet_(fleet), rng_(stream_seed(seed, "ships")) {}

bool Shipping::open_water(double x, double z, double draught) const {
    using namespace old_town;
    if (x > no_ships_x0 && x < no_ships_x1 && z < no_ships_below_z && z > 0) {
        return false;
    }
    return network_.atlas().ground(x, z) < sea_level - draught && !network_.near_bridge(x, z);
}

bool Shipping::clear_of_others(const Ship& ship, double x, double z) const {
    if (std::ranges::any_of(ferries_, [&](const Body& f) { return std::hypot(f.middle.x - x, f.middle.z - z) < (kind(ship).length + f.length) / 2 + kFromFerries; })) {
        return false;
    }
    return std::ranges::none_of(ships_, [&](const Ship& other) {
        return other.id != ship.id && std::hypot(other.x - x, other.z - z) < (kind(ship).length + kind(other).length) / 2 + kBetweenShips;
    });
}

bool Shipping::place(double x, double z, int kind_id, ThingId id) {
    const VehicleKind& k = fleet_.kinds[static_cast<std::size_t>(kind_id)];
    Ship ship{id, kind_id, 0, x, z, rng_.range(0, 2 * std::numbers::pi), 0, 0, 0};
    const double draught = k.is_long() && k.length > 20 ? kLargeDraught : kSmallDraught;
    for (int i = 0; i < 8; ++i) {
        const double angle = i * std::numbers::pi / 4;
        if (!open_water(x + std::cos(angle) * k.length, z + std::sin(angle) * k.length, draught)) {
            return false;
        }
    }
    if (!open_water(x, z, draught) || !clear_of_others(ship, x, z)) {
        return false;
    }
    ship.look = rng_.of(k.looks);
    ship.speed = k.top_speed * 0.5;
    ships_.push_back(ship);
    return true;
}

void Shipping::step(double seconds) {
    for (Ship& ship : ships_) {
        const VehicleKind& k = kind(ship);
        const double draught = k.length > 20 ? kLargeDraught : kSmallDraught;
        ship.until_new_whim -= seconds;
        if (ship.until_new_whim <= 0) {
            ship.until_new_whim = rng_.range(6, 20);
            ship.whim = rng_.range(-0.35, 0.35);
        }
        // How far one can see open water in a direction.
        const auto view = [&](double turned) {
            constexpr int kSteps = 6;
            for (int i = 1; i <= kSteps; ++i) {
                const double reach = k.length / 2 + i * std::max(6.0, k.length * 0.5);
                const double x = ship.x + std::cos(ship.heading + turned) * reach, z = ship.z + std::sin(ship.heading + turned) * reach;
                if (!open_water(x, z, draught) || !clear_of_others(ship, x, z)) {
                    return i - 1;
                }
            }
            return kSteps;
        };
        const int ahead = view(0);
        double turn = ship.whim;
        if (ahead < 6) {
            const int left = std::max(view(-0.5), view(-1.2)), right = std::max(view(0.5), view(1.2));
            turn = left > right ? -1 : 1;
        }
        ship.heading += std::clamp(turn, -1.0, 1.0) * kTurnRate * seconds;
        const double wanted = k.top_speed * std::clamp(ahead / 4.0, 0.0, 1.0);
        ship.speed += std::clamp(wanted - ship.speed, -0.8 * seconds, 0.4 * seconds);
        const double x = ship.x + std::cos(ship.heading) * ship.speed * seconds, z = ship.z + std::sin(ship.heading) * ship.speed * seconds;
        if (clear_of_others(ship, x, z) && open_water(x + std::cos(ship.heading) * k.length / 2, z + std::sin(ship.heading) * k.length / 2, draught - 1.5)) {
            ship.x = x;
            ship.z = z;
        } else {
            ship.speed = 0;
        }
    }
}

Body Shipping::body(const Ship& ship) const {
    return {{ship.x, kSurface, ship.z}, std::cos(ship.heading), std::sin(ship.heading), 0, kind(ship).length, kind(ship).width};
}

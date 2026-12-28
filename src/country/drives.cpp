#include "country/drives.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

#include "country/industry_kit.hpp"

namespace industry {

namespace {

std::optional<RoadKind> drive_kind(SiteKind kind) {
    switch (kind) {
        case SiteKind::power_station:
        case SiteKind::factory:
        case SiteKind::warehouses:
        case SiteKind::oil_works: return RoadKind::paved;
        case SiteKind::quarry:
        case SiteKind::sawmill:
        case SiteKind::wind_farm:
        case SiteKind::solar_farm: return RoadKind::dirt;
        default: return std::nullopt;
    }
}

struct Place {
    double x, z;
};

// A smooth curve that leaves the gate straight and heads for the road.
std::vector<Place> curve(Place from, Place first, Place second, Place to) {
    const double rough = std::hypot(first.x - from.x, first.z - from.z) + std::hypot(second.x - first.x, second.z - first.z) + std::hypot(to.x - second.x, to.z - second.z);
    const int count = std::max(4, static_cast<int>(rough * 1.2));
    std::vector<Place> places;
    for (int i = 0; i <= count; ++i) {
        const double t = static_cast<double>(i) / count, s = 1 - t;
        const double a = s * s * s, b = 3 * s * s * t, c = 3 * s * t * t, d = t * t * t;
        places.push_back({a * from.x + b * first.x + c * second.x + d * to.x, a * from.z + b * first.z + c * second.z + d * to.z});
    }
    return places;
}

double cost_of(const Atlas& atlas, const std::vector<Place>& places, const Site& own, std::span<const Site> sites, int rx, int rz) {
    constexpr double kEdge = 7;
    double cost = static_cast<double>(places.size());
    for (std::size_t i = 2; i < places.size(); i += 2) {
        const Place p = places[i];
        for (const Site& site : sites) {
            const double margin = &site == &own ? 3 : 7;
            if (p.x > site.x0 - margin && p.x < site.x1 + margin && p.z > site.z0 - margin && p.z < site.z1 + margin && (&site != &own || i > 8)) {
                cost += 200;
            }
        }
        if (p.x < rx * region_size + kEdge || p.z < rz * region_size + kEdge || p.x > (rx + 1) * region_size - kEdge || p.z > (rz + 1) * region_size - kEdge) {
            cost += 60;
        }
        if (i % 8 == 0) {
            const double t = static_cast<double>(i) / static_cast<double>(places.size());
            const double height = lerp(own.ground, own.road_height, t);
            cost += 1.5 * std::abs(atlas.ground(p.x, p.z) - height);
        }
    }
    return cost;
}

}  // namespace

std::vector<std::shared_ptr<const Highway>> drives_of(const Atlas& atlas, std::span<const Site> sites) {
    std::vector<std::shared_ptr<const Highway>> drives;
    for (const Site& site : sites) {
        const auto kind = drive_kind(site.kind);
        if (!kind || site.by_sea) {
            continue;
        }
        const int rx = static_cast<int>(std::floor(static_cast<double>(site.x0) / region_size)), rz = static_cast<int>(std::floor(static_cast<double>(site.z0) / region_size));
        const SiteGate gate = gate_of(site);
        const Place from{gate.x + 0.5 + dx(gate.out), gate.z + 0.5 + dz(gate.out)}, to{site.road_x, site.road_z};
        const double away = std::hypot(to.x - from.x, to.z - from.z);
        std::vector<Place> best;
        double least = std::numeric_limits<double>::max();
        // Bends of several sizes, to either side; the first is nearly straight.
        for (const double reach : {0.35, 0.6, 1.0}) {
            for (const double side : {0.0, 0.5, -0.5, 1.2, -1.2}) {
                const Place first{from.x + dx(gate.out) * away * reach, from.z + dz(gate.out) * away * reach};
                const double ax = to.x - from.x, az = to.z - from.z;
                const Place second{to.x - ax * 0.35 - az * side * 0.5, to.z - az * 0.35 + ax * side * 0.5};
                const auto places = curve(from, first, second, to);
                if (const double cost = cost_of(atlas, places, site, sites, rx, rz); cost < least) {
                    least = cost;
                    best = places;
                }
            }
        }
        auto road = std::make_shared<Highway>();
        road->kind = *kind;
        double travelled = 0;
        for (std::size_t i = 0; i < best.size(); ++i) {
            const Place a = best[i == 0 ? 0 : i - 1], b = best[std::min(i + 1, best.size() - 1)];
            const double step = std::max(1e-6, std::hypot(b.x - a.x, b.z - a.z));
            if (i > 0) {
                travelled += std::hypot(best[i].x - a.x, best[i].z - a.z);
            }
            RoadPoint p{};
            p.x = best[i].x;
            p.z = best[i].z;
            p.along_x = (b.x - a.x) / step;
            p.along_z = (b.z - a.z) / step;
            p.travelled = travelled;
            road->points.push_back(p);
        }
        // Level at both ends, and an even slope between.
        const double level = std::min(6.0, travelled * 0.15);
        road->x0 = road->z0 = std::numeric_limits<double>::max();
        road->x1 = road->z1 = std::numeric_limits<double>::lowest();
        for (RoadPoint& p : road->points) {
            const double t = clamp01((p.travelled - level) / std::max(1.0, travelled - 2 * level));
            p.height = lerp(site.ground, site.road_height, t);
            const double land = atlas.ground(p.x, p.z);
            p.carried = land < sea_level + 1 || p.height - land > 9 ? Carried::bridge : Carried::ground;
            constexpr double kMargin = 60;
            road->x0 = std::min(road->x0, p.x - kMargin);
            road->z0 = std::min(road->z0, p.z - kMargin);
            road->x1 = std::max(road->x1, p.x + kMargin);
            road->z1 = std::max(road->z1, p.z + kMargin);
        }
        drives.push_back(std::move(road));
    }
    return drives;
}

}  // namespace industry

#include "shops/place.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

#include "country/sites.hpp"

namespace shops {

void soften(double x, double z, double level, double& height, double& freedom) {
    constexpr double kWest = kCentreX * region_size, kEast = kWest + region_size, kNorth = kCentreZ * region_size, kSouth = kNorth + region_size;
    if (x <= kWest || x >= kEast || z <= kNorth || z >= kSouth) {
        return;
    }
    constexpr double kShare = 0.94;    // of all rises and dips that goes
    constexpr double kFade = 90;       // from the region's edges to the plain
    const double plain = smoothstep(kWest, kWest + kFade, x) * smoothstep(kEast, kEast - kFade, x) * smoothstep(kNorth, kNorth + kFade, z) * smoothstep(kSouth, kSouth - kFade, z);
    height += (level - height) * plain * kShare;
    freedom *= 1 - plain;
}

std::optional<Site> centre_site(const Atlas& atlas) {
    constexpr int kGrid = 8, kCells = region_size / kGrid, kBorder = 10;
    constexpr double kRoadRoom = 8, kVillageRoom = 46, kBuiltRoom = 8, kLongestDrive = 200;
    const int west = kCentreX * region_size, north = kCentreZ * region_size;
    std::vector<double> land(static_cast<std::size_t>(kCells) * kCells);
    const auto land_at = [&](int i, int k) -> double& { return land[static_cast<std::size_t>(k * kCells + i)]; };
    for (int k = 0; k < kCells; ++k) {
        for (int i = 0; i < kCells; ++i) {
            land_at(i, k) = atlas.ground(west + i * kGrid + 0.5, north + k * kGrid + 0.5);
        }
    }
    const auto roads = atlas.roads(kCentreX, kCentreZ);
    const auto built = atlas.built_up(kCentreX, kCentreZ);
    const auto village = atlas.village(kCentreX, kCentreZ);
    std::optional<Site> best;
    double least = std::numeric_limits<double>::max();
    for (const bool turned : {false, true}) {
        const int width = turned ? kCentreDeep : kCentreLong, depth = turned ? kCentreLong : kCentreDeep;
        for (int z = kBorder; z + depth < region_size - kBorder; z += kGrid) {
            for (int x = kBorder; x + width < region_size - kBorder; x += kGrid) {
                const double x0 = west + x, z0 = north + z, x1 = x0 + width - 1, z1 = z0 + depth - 1;
                const auto near = [&](double px, double pz, double room) { return px > x0 - room && px < x1 + room && pz > z0 - room && pz < z1 + room; };
                if (village && near(village->x, village->z, kVillageRoom)) {
                    continue;
                }
                if (std::ranges::any_of(built, [&](const Footprint& f) { return f.x0 < x1 + kBuiltRoom && f.x1 > x0 - kBuiltRoom && f.z0 < z1 + kBuiltRoom && f.z1 > z0 - kBuiltRoom; })) {
                    continue;
                }
                double low = std::numeric_limits<double>::max(), high = 0, sum = 0;
                int count = 0;
                for (int k = z / kGrid; k <= (z + depth) / kGrid; ++k) {
                    for (int i = x / kGrid; i <= (x + width) / kGrid; ++i) {
                        const double h = land_at(i, k);
                        low = std::min(low, h);
                        high = std::max(high, h);
                        sum += h;
                        ++count;
                    }
                }
                if (low < sea_level + 3) {
                    continue;
                }
                Site site{SiteKind::shopping_centre, static_cast<int>(x0), static_cast<int>(z0), static_cast<int>(x1), static_cast<int>(z1), static_cast<int>(std::lround(sum / count)), false, Dir::north, 0, 0, 0, 0};
                bool clear = true;
                double drive = kLongestDrive, freeway = region_size;
                for (const auto& road : roads) {
                    const double room = half_width_of(road->kind) + kRoadRoom;
                    for (std::size_t i = 0; clear && i < road->points.size(); i += 3) {
                        const RoadPoint& p = road->points[i];
                        clear = !near(p.x, p.z, room);
                        const double off_x = std::max({x0 - p.x, p.x - x1, 0.0}), off_z = std::max({z0 - p.z, p.z - z1, 0.0}), away = std::hypot(off_x, off_z);
                        if (road->kind == RoadKind::freeway) {
                            freeway = std::min(freeway, away);
                        }
                        const bool inside = p.x > west + 6 && p.x < west + region_size - 6 && p.z > north + 6 && p.z < north + region_size - 6;
                        if (road->kind == RoadKind::paved && p.carried == Carried::ground && inside && away < drive) {
                            drive = away;
                            site.front = off_x > off_z ? (p.x < x0 ? Dir::west : Dir::east) : (p.z < z0 ? Dir::north : Dir::south);
                            site.road_x = p.x;
                            site.road_z = p.z;
                            site.road_height = p.height;
                        }
                    }
                    if (!clear) {
                        break;
                    }
                }
                if (!clear || drive >= kLongestDrive) {
                    continue;
                }
                // The site moves up or down until cars can climb the drive.
                const int climb = static_cast<int>(1 + 0.15 * drive), road_level = static_cast<int>(std::floor(site.road_height));
                const int natural = site.ground;
                site.ground = std::clamp(natural, road_level - climb, road_level + climb);
                if (site.ground < sea_level + 3) {
                    continue;
                }
                // Level land first, then a short drive, then a view of it from the freeway.
                const double cost = (high - low) + 0.15 * drive + 0.1 * freeway + 3 * std::abs(site.ground - natural) + std::abs(site.ground - site.road_height);
                if (cost < least) {
                    least = cost;
                    site.seed = hash_at(stream_seed(atlas.seed(), "shopping centre"), kCentreX, 0, kCentreZ);
                    best = site;
                }
            }
        }
    }
    return best;
}

}  // namespace shops

// Where the railways run. Each joins two neighbouring cities beside the freeway, on the far side from the village, and
// ends in a terminus just inside each city. The capital has a terminus outside its walls.
#include <algorithm>
#include <cmath>

#include "country/atlas.hpp"
#include "core/world.hpp"

namespace {

constexpr double kMiddle = region_size / 2.0 + 0.5;
constexpr double kAcross = 166;          // from the middle of the city to the rails: between its first and second streets
constexpr double kInCity = kStationInCity - kBuffers;  // from the border to the buffers
constexpr double kStraight = kThroatEnd - kStationInCity + 2;  // beyond the border the line runs straight this far
constexpr double kLevel = kPlatformEnd - kStationInCity + 4;   // and level this far
constexpr double kMostBend = 22;         // sideways, half way; keeps every curve wider than 150 blocks
constexpr double kGrade = 0.028;
constexpr double kSteep = 0.045;         // where the cities lie at very different heights
constexpr double kSteepest = 0.055;
constexpr double kMostShift = 12;        // a terminus can lie this far below or above its street
constexpr double kRoadAbove = 13;        // from the rails up to a road that crosses over the wires
constexpr double kRoadBelow = 8;         // and down to one that lorries use below them
constexpr double kPavedGrade = 0.14;     // as roads are laid
constexpr double kFreewayCrossing = 36;  // the paved road is level this far round the freeway
constexpr double kGorge = 46;            // no terminus is dug deeper than this into a hill

// Brings both ends nearer to one height, the higher one into a cutting and the lower one onto arches.
std::pair<double, double> level_out(double from, double to, double run, double most_from, double most_to) {
    const double excess = std::max(0.0, std::abs(from - to) - kSteep * run), way = from > to ? 1 : -1;
    const double wanted = std::ceil(excess / 2);
    const double first = std::min(wanted, most_from), second = std::min(std::ceil(excess) - first, most_to);
    return {from - way * std::min(most_from, std::ceil(excess) - second), to + way * second};
}

double steepest(const Highway& road) {
    double most = 0;
    for (std::size_t i = 1; i < road.points.size(); ++i) {
        const RoadPoint &p = road.points[i - 1], &q = road.points[i];
        most = std::max(most, std::abs(q.height - p.height) / std::max(0.1, q.travelled - p.travelled));
    }
    return most;
}

const RoadPoint& nearest(const Highway& road, double x, double z) {
    return *std::ranges::min_element(road.points, {}, [&](const RoadPoint& p) { return std::hypot(p.x - x, p.z - z); });
}

// Where a road crosses above, its embankment covers the rails for a short way; above a road they lie on a bridge.
void pass(Highway& rails, double x, double z, double road_above) {
    constexpr double kUnderBank = 26, kOverRoad = 9;
    for (RoadPoint& p : rails.points) {
        const double away = std::hypot(p.x - x, p.z - z);
        if (road_above > 0 && away < kUnderBank) {
            p.carried = Carried::tunnel;
        } else if (road_above < 0 && away < kOverRoad) {
            p.carried = Carried::bridge;
        }
    }
}

}  // namespace

std::optional<double> Atlas::crosses_rail(const Through& freeway, const Highway& rails) const {
    const auto how = crossing(freeway);
    if (!how) {
        return std::nullopt;
    }
    const RoadPoint& q = freeway.road->points[freeway.crossing];
    const RoadPoint& r = nearest(rails, q.x, q.z);
    const double room = std::hypot(r.x - q.x, r.z - q.z) - kFreewayCrossing - half_width_of(RoadKind::rail) - 3;
    std::optional<double> best;
    double least = kPavedGrade;
    for (const double above : {0.0, kRoadAbove, -kRoadBelow}) {
        const double height = std::floor(r.height) + above;
        // A road must stay dry below, and rails in a tunnel can only be crossed on top.
        if ((above <= 0 && r.carried == Carried::tunnel) || (above < 0 && height < sea_level + 2)) {
            continue;
        }
        // On the level is best for everybody, so a bridge has to be a good deal gentler to be worth it.
        const double slope = std::abs(height - how->height) / room + (above == 0 ? 0 : 0.05);
        if (slope < least) {
            least = slope;
            best = above;
        }
    }
    return best;
}

Atlas::RoadPtr Atlas::railway(int region_x, int region_z) const {
    const auto [entry, is_new] = railways_.try_emplace({region_x, region_z});
    if (!is_new) {
        return entry->second;
    }
    const auto beside = through(region_x, region_z);
    if (!beside) {
        return nullptr;
    }
    const bool east = beside->east;
    const auto from = east ? city(region_x - 1, region_z) : city(region_x, region_z - 1);
    const auto to = east ? city(region_x + 1, region_z) : city(region_x, region_z + 1);
    if (from->character == Character::old_town || to->character == Character::old_town) {
        return nullptr;
    }
    const int side = beside->village_side != 0 ? -beside->village_side : hash_at(seed_, region_x, 9, region_z) % 2 == 0 ? 1 : -1;
    const double corner_x = region_x * region_size, corner_z = region_z * region_size;
    const auto place = [&](double along, double out) {
        const double across = kMiddle + side * (kAcross + out);
        return east ? Knot{corner_x + along, corner_z + across, 1, 0} : Knot{corner_x + across, corner_z + along, 0, 1};
    };
    const auto [from_height, to_height] = level_out(from->ground, to->ground, region_size - 2 * kLevel, kMostShift, kMostShift);
    const auto pins = [=](double x, double z) -> std::optional<double> {
        const double along = east ? x - corner_x : z - corner_z;
        return along < kLevel ? std::optional(from_height) : along > region_size - kLevel ? std::optional(to_height) : std::nullopt;
    };
    const Profile profile{from_height, to_height, kGrade, pins, {}};
    // It bends away from the freeway and back, more in one country than in another.
    const double bend = kMostBend * unit_at(seed_ ^ 0x7a11, region_x, 0, region_z);
    const RoadPtr road = lay(RoadKind::rail, {place(-kInCity, 0), place(kStraight, 0), place(region_size / 2.0, bend), place(region_size - kStraight, 0), place(region_size + kInCity, 0)}, profile, 0, 0);
    if (steepest(*road) > kSteepest || (crossing(*beside) && !crosses_rail(*beside, *road))) {
        return nullptr;
    }
    auto open = std::make_shared<Highway>(*road);
    if (!open_stations(*open)) {
        return nullptr;
    }
    if (const double above = road_over_rail(*beside, *open); above != 0) {
        const RoadPoint& q = beside->road->points[beside->crossing];
        const RoadPoint r = nearest(*open, q.x, q.z);
        pass(*open, r.x, r.z, above);
    }
    entry->second = open;
    return entry->second;
}

// Stations lie in the open, in a cutting if need be, but not in a gorge. Beyond the platforms a high hill may cover the
// tracks where they draw together.
bool Atlas::open_stations(Highway& rails) const {
    constexpr int kOpen = kPlatformEnd + 9, kCovered = 24;
    const auto last = static_cast<int>(rails.points.size()) - 1;
    for (const bool at_end : {false, true}) {
        bool covered = true;
        for (int u = kThroatEnd; u >= kBuffers; --u) {
            const int i = u - kBuffers;
            RoadPoint& p = rails.points[static_cast<std::size_t>(at_end ? last - i : i)];
            const double depth = ground(p.x, p.z) - p.height;
            covered = covered && u > kOpen && depth > kCovered;
            if (!covered && depth > kGorge) {
                return false;
            }
            p.carried = covered ? Carried::tunnel : Carried::ground;
        }
    }
    return true;
}

// From the next city to a terminus below the capital's car park, beside the sea. The village may be on the same side, so
// this line gives way to the roads: it dives under them, or crosses on a bridge.
Atlas::RoadPtr Atlas::capital_railway(int region_x, int region_z) const {
    if (region_z != 0 || std::abs(region_x) != 1) {
        return nullptr;
    }
    const auto [entry, is_new] = capital_railways_.try_emplace({region_x, region_z});
    if (!is_new) {
        return entry->second;
    }
    const auto other = city(2 * region_x, 0);
    if (!other) {
        return nullptr;
    }
    const bool east = region_x == 1;
    const double corner = region_x * region_size;
    // Blocks from the capital's edge, whichever way that is.
    const auto x_at = [&](double out) { return east ? corner + out : corner + region_size - out; };
    const double heading = east ? 1 : -1;
    const double street = capital_station_height(east), buffers = kCapitalStation + kBuffers + 0.5, level = kCapitalStation + kPlatformEnd + 4;
    auto [here, there] = level_out(street, other->ground, region_size - level - kLevel, kMostShift, kMostShift);
    std::vector<Knot> knots{{x_at(buffers), kCapitalStationZ, heading, 0},
                            {x_at(kCapitalStation + kThroatEnd + 2), kCapitalStationZ, heading, 0},
                            {x_at(region_size - kStraight), kMiddle + kAcross, heading, 0},
                            {x_at(region_size + kInCity), kMiddle + kAcross, heading, 0}};
    std::vector<RoadPtr> crossed;
    for (int x = region_x - 1; x <= region_x; ++x) {
        for (const auto& [z, eastward] : {std::pair{0, true}, {0, false}}) {
            if (auto road = country_road(x, z, eastward)) {
                crossed.push_back(std::move(road));
            }
        }
    }
    std::vector<std::pair<Knot, double>> passes;  // places with a height that the rails must have there
    const auto out_of = [=](double x) { return east ? x - corner : corner + region_size - x; };
    const auto profile = [&]() -> Profile {
        return {here, there, kGrade, [&, station = here, end = there](double x, double z) -> std::optional<double> {
                    const double out = out_of(x);
                    if (out < level) {
                        return station;
                    }
                    if (out > region_size - kLevel) {
                        return end;
                    }
                    for (const auto& [at, height] : passes) {
                        if (std::hypot(at.x - x, at.z - z) < half_width_of(RoadKind::paved) + 3) {
                            return height;
                        }
                    }
                    return std::nullopt;
                }, {}};
    };
    RoadPtr line;
    constexpr int kTries = 4;
    for (int attempt = 0; attempt < kTries; ++attempt) {
        line = lay(RoadKind::rail, knots, profile(), 0, 0);
        const std::size_t before = passes.size();
        for (const RoadPtr& road : crossed) {
            for (const RoadPoint& p : road->points) {
                const RoadPoint& r = nearest(*line, p.x, p.z);
                if (std::hypot(r.x - p.x, r.z - p.z) < 0.8 && std::ranges::none_of(passes, [&](const auto& pass) { return std::hypot(pass.first.x - r.x, pass.first.z - r.z) < 20; })) {
                    const double under = std::floor(p.height) - kRoadAbove, over = std::ceil(p.height) + kRoadBelow;
                    if (r.height > under && r.height < over) {
                        passes.push_back({{r.x, r.z}, r.height - under < over - r.height ? under : over});
                    }
                }
            }
        }
        if (passes.size() == before) {
            break;
        }
        // Where a pass lies too high or too low for a gentle climb, the station on that side moves up or down with it.
        for (const auto& [at, height] : passes) {
            constexpr double kSpare = 12;
            const double out = out_of(at.x), first = kSteep * std::max(0.0, out - level - kSpare), second = kSteep * std::max(0.0, region_size - kLevel - out - kSpare);
            here = std::clamp(std::round(std::clamp(here, height - first, height + first)), street - kMostShift, street + kMostShift);
            there = std::clamp(std::round(std::clamp(there, height - second, height + second)), other->ground - kMostShift, other->ground + kMostShift);
        }
    }
    if (steepest(*line) > kSteepest) {
        return nullptr;
    }
    if (const auto near = village(region_x, region_z)) {
        constexpr double kQuiet = 62;
        if (std::ranges::any_of(line->points, [&](const RoadPoint& p) { return p.carried != Carried::tunnel && std::hypot(p.x - near->x, p.z - near->z) < kQuiet; })) {
            return nullptr;
        }
    }
    auto open = std::make_shared<Highway>(*line);
    if (!open_stations(*open)) {
        return nullptr;
    }
    for (const RoadPtr& road : crossed) {
        for (const RoadPoint& p : road->points) {
            const RoadPoint r = nearest(*open, p.x, p.z);
            if (std::hypot(r.x - p.x, r.z - p.z) < 0.8) {
                pass(*open, r.x, r.z, p.height - r.height);
            }
        }
    }
    entry->second = open;
    return entry->second;
}

double Atlas::capital_station_height(bool east) const {
    constexpr double kBelowParking = 14;
    return std::max(capital_gate(east).height - kBelowParking, sea_level + 6.0);
}

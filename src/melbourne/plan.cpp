#include "melbourne/plan.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace melbourne {

namespace {

using enum StreetKind;

// Only the main roads out of Melbourne reach the edge of the region, where the roads outside take them up (see exits()):
// Royal Parade and Hoddle Street to the north, Victoria Parade, the Eastern Freeway and Wellington Parade to the east,
// Kingsway, St Kilda Road and Punt Road to the south, Dynon and Footscray Road to the west. All others end on a street.
constexpr std::array kStreets{
    // From west to east.
    Street{"Harbour Esplanade", true, 36, 100, 292, car},
    Street{"Spencer St", true, 86, 60, 356, tram},
    Street{"King St", true, 128, 60, 356, car},
    Street{"Kingsway", true, 128, 356, 511, car},
    Street{"William St", true, 170, 60, 356, tram},
    Street{"Queen St", true, 212, 60, 356, car},
    Street{"Royal Pde", true, 256, 0, 60, boulevard},
    Street{"Elizabeth St", true, 256, 60, 356, tram},
    Street{"Swanston St", true, 304, 60, 356, mall},
    Street{"St Kilda Rd", true, 304, 356, 511, grand},
    Street{"Russell St", true, 346, 60, 356, car},
    Street{"Exhibition St", true, 384, 60, 356, car},
    Street{"Batman Ave", true, 384, 356, 456, car},
    Street{"Punt Rd", true, 384, 456, 511, car},
    Street{"Spring St", true, 426, 60, 356, car},
    Street{"Hoddle St", true, 474, 0, 356, car},
    // From north to south.
    Street{"Victoria St", false, 60, 86, 426, tram},
    Street{"Victoria Pde", false, 60, 426, 511, tram},
    Street{"La Trobe St", false, 100, 36, 426, tram},
    Street{"Dynon Rd", false, 128, 0, 36, car},
    Street{"Lt Lonsdale St", false, 132, 86, 304, little, -1},
    Street{"Lt Lonsdale St", false, 132, 346, 426, little, 1},
    Street{"Lonsdale St", false, 164, 86, 426, car},
    Street{"Lt Bourke St", false, 196, 86, 426, little, -1},
    Street{"Bourke St", false, 228, 86, 256, tram},
    Street{"Bourke St Mall", false, 228, 256, 304, mall},
    Street{"Bourke St", false, 228, 304, 426, tram},
    Street{"Footscray Rd", false, 256, 0, 36, boulevard},
    Street{"Eastern Fwy", false, 256, 474, 511, boulevard},
    Street{"Lt Collins St", false, 260, 86, 426, little, 1},
    Street{"Collins St", false, 292, 36, 426, tram},
    Street{"Flinders Ln", false, 324, 86, 426, little, -1},
    Street{"Flinders St", false, 356, 86, 426, tram},
    Street{"Wellington Pde", false, 356, 426, 511, tram},
    Street{"City Rd", false, 500, 128, 304, car},
};

struct RiverPoint {
    double x, z, half;
};
// From the falls in the east to the edge of the city, and on to the bay.
constexpr std::array kRiver{RiverPoint{506, 474, 11}, RiverPoint{480, 473, 11},  RiverPoint{440, 464, 12}, RiverPoint{405, 442, 14}, RiverPoint{365, 424, 16},
                            RiverPoint{330, 419, 17}, RiverPoint{200, 419, 17},  RiverPoint{70, 421, 17},  RiverPoint{36, 434, 17},  RiverPoint{22, 470, 17},
                            RiverPoint{18, 511, 17},  RiverPoint{20, 560, 18},   RiverPoint{44, 640, 20},  RiverPoint{60, 740, 22},  RiverPoint{70, 860, 26}};

double rectangle(double x, double z, double x0, double z0, double x1, double z1) {
    const double dx = std::max(x0 - x, x - x1), dz = std::max(z0 - z, z - z1);
    return std::hypot(std::max(dx, 0.0), std::max(dz, 0.0)) + std::min(std::max(dx, dz), 0.0);
}

double from_river(double x, double z, double wander) {
    double best = 1e9;
    for (std::size_t i = 0; i + 1 < kRiver.size(); ++i) {
        const RiverPoint &a = kRiver[i], &b = kRiver[i + 1];
        const double ax = b.x - a.x, az = b.z - a.z;
        const double t = clamp01(((x - a.x) * ax + (z - a.z) * az) / (ax * ax + az * az));
        best = std::min(best, std::hypot(x - a.x - ax * t, z - a.z - az * t) - lerp(a.half, b.half, t));
    }
    // Quays in the city are straight; the banks further out are not.
    return best + wander * 9 * (noise2(0x3e1b, x / 26, z / 26) - 0.5);
}

}  // namespace

std::span<const Street> streets() { return kStreets; }

std::span<const double> Street::lanes() const {
    static constexpr std::array kTram{5.6}, kCar{2.0}, kLittle{0.0};
    static constexpr std::array kBoulevard{4.0, 8.0}, kGrand{5.8, 9.8};
    switch (kind) {
        case tram: return kTram;
        case car: return kCar;
        case little: return kLittle;
        case boulevard: return kBoulevard;
        case grand: return kGrand;
        case mall: return {};
    }
    return {};
}

int Crossing::half_x() const { return std::max(north != nullptr ? half_road(north->kind) : 0, south != nullptr ? half_road(south->kind) : 0); }
int Crossing::half_z() const { return std::max(west != nullptr ? half_road(west->kind) : 0, east != nullptr ? half_road(east->kind) : 0); }

const std::vector<Crossing>& crossings() {
    static const std::vector<Crossing> kAll = [] {
        std::set<std::pair<int, int>> places;
        for (const Street& a : kStreets) {
            for (const Street& b : kStreets) {
                if (a.north_south && !b.north_south && a.line >= b.from && a.line <= b.to && b.line >= a.from && b.line <= a.to) {
                    places.emplace(a.line, b.line);
                }
            }
        }
        std::vector<Crossing> all;
        for (const auto& [x, z] : places) {
            Crossing c{x, z};
            for (const Street& s : kStreets) {
                const int along = s.north_south ? z : x;
                if (s.line != (s.north_south ? x : z) || along < s.from || along > s.to) {
                    continue;
                }
                if (along > s.from) {
                    (s.north_south ? c.north : c.west) = &s;
                }
                if (along < s.to) {
                    (s.north_south ? c.south : c.east) = &s;
                }
            }
            all.push_back(c);
        }
        return all;
    }();
    return kAll;
}

double from_water(double x, double z) {
    const double river = from_river(x, z, 0);
    // Victoria Harbour, and the way out of it to the river.
    const double harbour = std::min(rectangle(x, z, 5, 72, 25, 400), rectangle(x, z, 9, 380, 25, 440));
    return std::min(river, harbour);
}

double shape_ground(double wx, double wz, double land) {
    constexpr double kBlend = 230;
    const double x = wx - kX0, z = wz - kZ0;
    double out = rectangle(x, z, 0, 0, region_size, region_size);
    if (out > 640) {
        return land;
    }
    if (out <= 0) {
        return street_level;  // the builders cut the water themselves
    }
    double height = lerp(land, street_level, smoothstep(kBlend, 10, out * (0.7 + 0.6 * fbm2(0x3e1a, wx / 110, wz / 110, 2))));
    // The river goes on through the suburbs until it meets the bay.
    const double bank = from_river(x, z, smoothstep(0, 40, out));
    if (z > region_size - 1 && bank < 60) {
        const double bed = bank < 0 ? std::max(56.0, 62 + bank * 0.7) : sea_level - 1 + 0.6 + bank * lerp(1.2, 0.22, smoothstep(0, 50, out));
        height = std::min(height, bed);
    }
    return height;
}

int freeway_gate(Dir side) { return side == Dir::south ? 304 : 256; }
int country_gate(Dir side, bool second) {
    switch (side) {
        case Dir::north: return 474;
        case Dir::east: return second ? 356 : 60;
        case Dir::south: return second ? 384 : 128;
        case Dir::west: return 128;
    }
    return 128;
}

GateLines gate_lines(Dir side) {
    const int station_high = side == Dir::east ? (kStationLand.z0 + kStationLand.z1) / 2 : 400;
    return {country_gate(side, false), 192, freeway_gate(side), station_high, country_gate(side, true)};
}

const std::vector<Exit>& exits() {
    static const std::vector<Exit> kAll = [] {
        std::vector<Exit> all;
        for (const Street& s : kStreets) {
            if (s.from == 0) {
                all.push_back({s.north_south ? s.line : 0, s.north_south ? 0 : s.line, s.north_south ? Dir::north : Dir::west, half_road(s.kind), half_street(s.kind), street_level, s.name, s.kind});
            }
            if (s.to == region_size - 1) {
                all.push_back({s.north_south ? s.line : s.to, s.north_south ? s.to : s.line, s.north_south ? Dir::south : Dir::east, half_road(s.kind), half_street(s.kind), street_level, s.name, s.kind});
            }
        }
        return all;
    }();
    return kAll;
}

const std::vector<TramLine>& tram_lines() {
    static const std::vector<TramLine> kLines{
        {"1", {{304, 62}, {304, 509}}, {{"Victoria St", 304, 80}, {"State Library", 304, 118}, {"Bourke St Mall", 304, 212}, {"Town Hall", 304, 276}, {"Federation Square", 304, 378}, {"Arts Precinct", 304, 460}}},
        {"19", {{256, 74}, {256, 344}}, {{"Queen Victoria Market", 256, 80}, {"Melbourne Central", 256, 148}, {"Bourke St Mall", 256, 244}, {"Flinders St Station", 256, 338}}},
        {"86", {{40, 100}, {86, 100}, {86, 228}, {424, 228}}, {{"Docklands", 58, 100}, {"Southern Cross Station", 86, 180}, {"William St", 190, 228}, {"Bourke St Mall", 280, 228}, {"Russell St", 326, 228}, {"Parliament", 406, 228}}},
        {"109", {{40, 292}, {424, 292}}, {{"Harbour Esplanade", 58, 292}, {"Southern Cross Station", 108, 292}, {"William St", 190, 292}, {"Town Hall", 280, 292}, {"Exhibition St", 366, 292}, {"Parliament", 406, 292}}},
        {"70", {{88, 356}, {508, 356}}, {{"Spencer St", 108, 356}, {"Market St", 190, 356}, {"Flinders St Station", 280, 356}, {"Russell St", 326, 356}, {"MCG", 440, 356}}},
        {"30", {{88, 100}, {424, 100}}, {{"Flagstaff", 150, 100}, {"Melbourne Central", 280, 100}, {"Russell St", 366, 100}}},
        {"57", {{88, 60}, {472, 60}}, {{"Queen Victoria Market", 230, 60}, {"RMIT", 326, 60}, {"Exhibition Building", 406, 60}}},
        {"58", {{170, 62}, {170, 354}}, {{"Queen Victoria Market", 170, 80}, {"Lonsdale St", 170, 148}, {"Bourke St", 170, 244}, {"Flinders Ln", 170, 338}}},
    };
    return kLines;
}

}  // namespace melbourne

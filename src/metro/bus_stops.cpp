#include "metro/bus_stops.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <utility>

#include "metro/layout.hpp"

namespace metro {

namespace {

constexpr int kSpacing = kBlock, kFirstStreet = kFirst, kBoulevardIndex = 3;
constexpr double kStreetLane = 2, kStreetKerb = 4, kBoulevardLane = 8, kBoulevardKerb = 11;
constexpr int kHalfShelter = 4;

constexpr std::array<std::string_view, 24> kPlaces{"Market Hall", "Old Mill", "Linden Row", "Museum", "Fountain", "River Gate", "Clock Tower", "Garden Lane", "Foundry", "Concert Hall", "Park Side", "North Yard",
                                                   "Observatory", "Baker Corner", "Library", "Swan Pond", "Tram Depot", "Theatre", "Orchard End", "Glass Works", "Harbour View", "Chapel", "School Lane", "Spring Hill"};

BusStop stop_on(const StreetPiece& piece, double at, double y) {
    const double length = std::hypot(piece.x1 - piece.x0, piece.z1 - piece.z0);
    const double ax = (piece.x1 - piece.x0) / length, az = (piece.z1 - piece.z0) / length;
    // Right of south (+z) is west (-x).
    const double out = kKerbSide * piece.kerb;
    return {"", piece.x0 + ax * at - az * out, y, piece.z0 + az * at + ax * out, ax, az, -az * kKerbSide, ax * kKerbSide, piece.kerb - piece.lane, false, ""};
}

}  // namespace

void add_bus_line(BusPlan& plan, int number, const std::string& colour, const std::vector<StreetPiece>& loop, double y, double apart) {
    BusLine line{number, colour, {}};
    double since = apart;  // so that the first piece gets one
    for (const StreetPiece& piece : loop) {
        const double length = std::hypot(piece.x1 - piece.x0, piece.z1 - piece.z0);
        const double half = length / 2;
        since += half;
        if (since >= apart) {
            BusStop stop = stop_on(piece, half, y);
            stop.colour = colour;
            const auto same = std::ranges::find_if(plan.stops, [&](const BusStop& s) { return !s.coach && std::hypot(s.x - stop.x, s.z - stop.z) < 12; });
            if (same != plan.stops.end()) {
                line.stops.push_back(static_cast<int>(same - plan.stops.begin()));  // two lines share it
            } else {
                stop.name = kPlaces[plan.stops.size() % kPlaces.size()];
                line.stops.push_back(static_cast<int>(plan.stops.size()));
                plan.stops.push_back(std::move(stop));
            }
            since = 0;
        }
        since += half;
    }
    plan.lines.push_back(std::move(line));
}

void add_coach_stop(BusPlan& plan, const StreetPiece& piece, double y) {
    BusStop stop = stop_on(piece, std::hypot(piece.x1 - piece.x0, piece.z1 - piece.z0) / 2, y);
    stop.coach = true;
    stop.colour = "white";
    stop.name = std::format("Coaches {}", std::abs(stop.along_x) > 0.5 ? (stop.along_x > 0 ? "East" : "West") : (stop.along_z > 0 ? "South" : "North"));
    plan.stops.push_back(std::move(stop));
}

BusPlan bus_plan(const CitySite& site) {
    BusPlan plan;
    const double x0 = site.region_x * region_size + 0.5, z0 = site.region_z * region_size + 0.5, y = site.ground + 1;
    const auto street = [](int index) { return kFirstStreet + index * kSpacing; };
    // Buses only make the wide turns, across the oncoming traffic: the narrow ones would take them over the pavement. So
    // every line is a ring, against the clock where one drives on the right.
    struct Ring {
        int west, east, north, south;
        std::string_view colour;
    };
    static constexpr std::array kRings{Ring{2, 4, 2, 4, "red"}, Ring{1, 5, 1, 5, "green"}, Ring{0, 2, 1, 5, "blue"}, Ring{4, 6, 1, 5, "orange"}};
    int number = 1;
    for (const Ring& ring : kRings) {
        std::vector<StreetPiece> loop;
        const auto piece = [&](int i0, int k0, int i1, int k1) { loop.push_back({x0 + street(i0), z0 + street(k0), x0 + street(i1), z0 + street(k1), kStreetLane, kStreetKerb}); };
        for (int k = ring.south; k > ring.north; --k) {
            piece(ring.east, k, ring.east, k - 1);
        }
        for (int i = ring.east; i > ring.west; --i) {
            piece(i, ring.north, i - 1, ring.north);
        }
        for (int k = ring.north; k < ring.south; ++k) {
            piece(ring.west, k, ring.west, k + 1);
        }
        for (int i = ring.west; i < ring.east; ++i) {
            piece(i, ring.south, i + 1, ring.south);
        }
        if (kDriveOnLeft) {
            std::ranges::reverse(loop);
            for (StreetPiece& p : loop) {
                std::swap(p.x0, p.x1);
                std::swap(p.z0, p.z1);
            }
        }
        add_bus_line(plan, number, std::string(ring.colour), loop, y, number == 1 ? kSpacing : 1.5 * kSpacing);
        ++number;
    }
    // Past the middle of the city, on each of the four ways out.
    const double middle = street(kBoulevardIndex);
    for (const auto& [ax, az] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
        add_coach_stop(plan, {x0 + middle + ax * 8, z0 + middle + az * 8, x0 + middle + ax * kSpacing, z0 + middle + az * kSpacing, kBoulevardLane, kBoulevardKerb}, y);
    }
    return plan;
}

namespace {

// Where a column lies as seen from a stop: along the kerb, and away from the road.
std::pair<int, int> seen_from(const BusStop& stop, int x, int z) {
    const double ox = x + 0.5 - stop.x, oz = z + 0.5 - stop.z;
    return {static_cast<int>(std::lround(ox * stop.along_x + oz * stop.along_z)), static_cast<int>(std::lround(ox * stop.away_x + oz * stop.away_z))};
}

}  // namespace

bool at_bus_stop(const BusPlan& plan, int x, int z) {
    return std::ranges::any_of(plan.stops, [&](const BusStop& stop) {
        const auto [along, back] = seen_from(stop, x, z);
        // Trees and lamps behind it would grow into its roof.
        return std::abs(along) <= kHalfShelter + 2 && back >= -1 && back <= 5;
    });
}

void build_bus_stops(World& world, const BusPlan& plan, int ground) {
    for (const BusStop& stop : plan.stops) {
        const auto set = [&](int along, int h, int back, std::string_view state) {
            const int x = static_cast<int>(std::floor(stop.x + stop.along_x * along + stop.away_x * back)), z = static_cast<int>(std::floor(stop.z + stop.along_z * along + stop.away_z * back));
            world.set(x, ground + h, z, world.id(state));
        };
        for (int along = -kHalfShelter; along <= kHalfShelter; ++along) {
            for (int back = 0; back <= 1; ++back) {
                for (int h = 1; h <= 4; ++h) {
                    set(along, h, back, "air");
                }
            }
            set(along, 0, 0, along % 2 == 0 ? "yellow_concrete" : "smooth_stone");  // a warning strip along the kerb
            set(along, 0, 1, "smooth_stone");
        }
        // The names of the four ways, for what has to face one of them.
        const auto facing = [&](double x, double z) { return std::abs(x) > std::abs(z) ? (x > 0 ? "east" : "west") : (z > 0 ? "south" : "north"); };
        const std::string from_road = facing(stop.away_x, stop.away_z), to_road = facing(-stop.away_x, -stop.away_z);
        // Two glazed ends, a flat roof with a coloured edge and lamps, a bench, a timetable and a sign.
        for (const int end : {-3, 3}) {
            set(end, 1, 1, "light_gray_stained_glass_pane");
            set(end, 2, 1, "light_gray_stained_glass_pane");
        }
        for (int along = -3; along <= 3; ++along) {
            set(along, 3, 0, stop.coach ? "smooth_quartz_slab[type=bottom]" : "smooth_stone_slab[type=bottom]");
            set(along, 3, 1, std::format("{}_concrete", stop.colour));
        }
        for (const int along : {-2, 2}) {
            set(along, 2, 1, "lantern[hanging=true]");
        }
        for (int along = -1; along <= 1; ++along) {
            set(along, 1, 1, std::format("spruce_stairs[facing={},half=bottom]", from_road));
        }
        set(2, 1, 1, std::format("lectern[facing={},has_book=true,powered=false]", to_road));
        set(kHalfShelter, 1, 1, "polished_deepslate_wall");
        set(kHalfShelter, 2, 1, "iron_bars");
        set(kHalfShelter, 3, 1, "iron_bars");
        set(kHalfShelter, 4, 1, std::format("{}_concrete", stop.colour));
    }
}

}  // namespace metro

// What the city has put on its footpaths, each where it was counted: seats, bins, rails for bicycles, planters. Their shapes are by eye.
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

#include "engine/tools/smooth_street/sight.hpp"
#include "engine/tools/smooth_street/town.hpp"

namespace street {

namespace {

Solid seat() {
    Solid out;
    const Front f{};
    for (const float x : {-0.75F, 0.75F}) {
        box(out, Stuff::dark_steel, f, {x - 0.04F, 0, -0.22F}, {x + 0.04F, 0.42F, 0.22F}, kNoBottom), box(out, Stuff::dark_steel, f, {x - 0.04F, 0.42F, -0.26F}, {x + 0.04F, 0.85F, -0.2F});
    }
    for (int i = 0; i < 4; ++i) {
        const float z = -0.2F + 0.12F * static_cast<float>(i);
        box(out, Stuff::front_rose, f, {-0.95F, 0.42F, z}, {0.95F, 0.46F, z + 0.09F});
    }
    for (const float y : {0.58F, 0.72F}) {
        box(out, Stuff::front_rose, f, {-0.95F, y, -0.2F}, {0.95F, y + 0.1F, -0.165F});
    }
    return out;
}
Solid bin() {
    Solid out;
    const Front f{};
    turned(out, Stuff::bin_green, f, {{0.30F, 0}, {0.32F, 0.06F}, {0.32F, 0.9F}, {0.34F, 0.92F}, {0.34F, 1.0F}, {0.16F, 1.14F}, {0, 1.16F}}, 18);
    box(out, Stuff::black, f, {-0.16F, 0.74F, 0.27F}, {0.16F, 0.88F, 0.325F}, kNoBack);
    return out;
}
Solid bicycle_rail() {
    Solid out;
    const std::array<Vec3, 6> path{{{-0.38F, 0, 0}, {-0.38F, 0.70F, 0}, {-0.28F, 0.82F, 0}, {0.28F, 0.82F, 0}, {0.38F, 0.70F, 0}, {0.38F, 0, 0}}};
    bars(out, Stuff::steel, path, 0.025F, 8);
    return out;
}
Solid planter() {
    Solid out;
    const Front f{};
    box(out, Stuff::dark_steel, f, {-0.6F, 0, -0.6F}, {0.6F, 0.62F, 0.6F}, kNoBottom | kNoTop);
    box(out, Stuff::earth, f, {-0.56F, 0.5F, -0.56F}, {0.56F, 0.56F, 0.56F}, kNoBottom | kNoSides | kNoBack);
    // Low plants: cards that cross each other.
    for (int i = 0; i < 7; ++i) {
        const float a = 0.45F * static_cast<float>(i), x = std::cos(a) * 0.55F, z = std::sin(a) * 0.55F;
        face(out, Stuff::leaves_pale, {{-x, 0.5F, -z}, {x, 0.5F, z}, {x, 1.15F, z}, {-x, 1.15F, -z}});
    }
    return out;
}
Solid fountain() {
    Solid out;
    turned(out, Stuff::dark_steel, Front{}, {{0.16F, 0}, {0.12F, 0.1F}, {0.10F, 0.8F}, {0.2F, 0.9F}, {0.2F, 0.96F}, {0, 0.93F}}, 14);
    return out;
}

}  // namespace

void build_furniture(Town& to, const MapCut& cut, const Land& land) {
    std::array<Stamp, 5> stamps{{{.name = "seats", .solid = seat(), .stands = {}}, {.name = "bins", .solid = bin(), .stands = {}}, {.name = "bicycle rails", .solid = bicycle_rail(), .stands = {}}, {.name = "planters", .solid = planter(), .stands = {}}, {.name = "fountains", .solid = fountain(), .stands = {}}}};
    constexpr std::array<std::string_view, 5> kKinds{"Seat", "Litter Bin", "Bicycle Rails", "Floral Crate/Planter Box", "Drinking Fountain"};
    for (const Piece& piece : cut.pieces) {
        const double u = dot(piece.at, kAlongFlinders), v = dot(piece.at, kAlongSwanston);
        if (!(u > kNearWest + 5 && u < kNearEast - 5 && v > kNearNorth + 5 && v < kNearSouth - 5) || land.to_road(piece.at) < 0.3) {
            continue;
        }
        for (std::size_t i = 0; i < kKinds.size(); ++i) {
            if (piece.kind == kKinds[i]) {
                // Square to the kerb: which way that is say two points beside it.
                constexpr double kAside = 0.5;
                const double du = land.to_road(piece.at + kAlongFlinders * kAside) - land.to_road(piece.at - kAlongFlinders * kAside), dv = land.to_road(piece.at + kAlongSwanston * kAside) - land.to_road(piece.at - kAlongSwanston * kAside);
                const bool along = std::abs(dv) >= std::abs(du);  // the road runs along Flinders Street
                constexpr float kGrid = 0.3539F;                  // that street's own turn
                const float turn = kGrid + (along ? (dv > 0 ? 0.0F : 3.1416F) : (du > 0 ? 1.5708F : -1.5708F)) + (i == 2 ? 1.5708F : 0.0F);
                stamps[i].stands.push_back({.at = {static_cast<float>(piece.at.x), static_cast<float>(land.level(piece.at)), static_cast<float>(piece.at.z)}, .turn = turn});
            }
        }
    }
    for (Stamp& stamp : stamps) {
        to.stamps.push_back(std::move(stamp));
    }
}

// Cars stand at the left kerb of streets without trams, as far from a crossing as the law wants it. Which ones and how many is by chance.
void build_parking(Town& to, const Land& land) {
    constexpr double kApart = 6.6, kFromKerb = 1.15;
    const auto to_other = [&](const Roadway& own, Point at) {
        double out = 1000;
        for (const Roadway& other : land.roads()) {
            if (other.name != own.name && at.x > other.least.x - 40 && at.x < other.most.x + 40 && at.z > other.least.z - 40 && at.z < other.most.z + 40) {
                out = std::min(out, distance_to_line(other.line, false, at) - other.half);
            }
        }
        return out;
    };
    std::uint32_t number = 0;
    for (const Roadway& road : land.roads()) {
        if (road.lanes == 0 || road.name == "Swanston Street" || road.name == "St Kilda Road" || road.name.empty()) {
            continue;
        }
        for (std::size_t i = 0; i + 1 < road.line.size(); ++i) {
            const Point a = road.line[i], way = unit(road.line[i + 1] - a), right = right_of(way);
            for (double gone = kApart / 2; gone < length(road.line[i + 1] - a); gone += kApart) {
                for (const double side : {-1.0, 1.0}) {
                    ++number;
                    const Point at = a + way * gone + right * (side * (road.half - kFromKerb));
                    const double u = dot(at, kAlongFlinders), v = dot(at, kAlongSwanston);
                    const bool kerb = land.to_road(at + right * (side * (kFromKerb + 0.6))) > 0.2 && land.to_road(at) < -0.7;
                    // On the right of a street that goes both ways stand those that came the other way.
                    if (!(u > kNearWest + 10 && u < kNearEast - 10 && v > kNearNorth + 10 && v < 60) || !kerb || to_other(road, at) < 24 || land.under(at).stop < 7 || chance(number, 90) < 0.42F) {
                        continue;
                    }
                    const Point ahead = side > 0 && !road.one_way ? way * -1 : way;
                    to.parked.push_back({.at = {static_cast<float>(at.x), static_cast<float>(land.road_height(at)), static_cast<float>(at.z)}, .turn = static_cast<float>(std::atan2(-ahead.x, -ahead.z)), .kind = chance(number, 91), .paint = chance(number, 92)});
                }
            }
        }
    }
}

}  // namespace street

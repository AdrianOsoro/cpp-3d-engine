#include "engine/tools/smooth_street/road_things.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>

#include "engine/tools/smooth_street/sight.hpp"
#include "engine/tools/smooth_street/town.hpp"

namespace street {

namespace {

constexpr Point kCrossing{3, -12.5};
constexpr double kNearBy = 130;  // from the crossing: farther away nobody sees them
constexpr float kGridTurn = 0.3539F;

// From a place on the road straight to the side: where the kerb is, if there is one within so many metres.
std::optional<Point> kerb_from(const Land& land, Point at, Point side, double most) {
    constexpr double kStep = 0.5;
    for (double t = 0; t < most; t += kStep) {
        if (land.to_road(at + side * (t + kStep)) > 0) {
            double low = t, high = t + kStep;
            for (int i = 0; i < 12; ++i) {
                const double middle = (low + high) / 2;
                (land.to_road(at + side * middle) > 0 ? high : low) = middle;
            }
            return at + side * high;
        }
    }
    return std::nullopt;
}
Vec3 on(Point p, double high) { return {static_cast<float>(p.x), static_cast<float>(high), static_cast<float>(p.z)}; }

Solid round_cover() {
    Solid out;
    const Front f{};
    turned(out, Stuff::cover_iron, f, {{0.36F, -0.01F}, {0.36F, 0.006F}, {0.31F, 0.006F}, {0.305F, 0.001F}, {0.295F, 0.001F}, {0.29F, 0.007F}, {0, 0.007F}}, 36);
    for (const float x : {-0.17F, 0.17F}) {  // where one lifts it
        box(out, Stuff::groove, f, {x - 0.035F, 0.006F, -0.012F}, {x + 0.035F, 0.0078F, 0.012F}, kNoBottom);
    }
    return out;
}
Solid square_cover() {
    Solid out;
    const Front f{};
    box(out, Stuff::cover_iron, f, {-0.48F, -0.01F, -0.33F}, {0.48F, 0.004F, 0.33F}, kNoBottom);
    box(out, Stuff::cover_iron, f, {-0.44F, 0, -0.29F}, {-0.01F, 0.008F, 0.29F}, kNoBottom), box(out, Stuff::cover_iron, f, {0.01F, 0, -0.29F}, {0.44F, 0.008F, 0.29F}, kNoBottom);
    return out;
}
Solid drain() {
    Solid out;
    const Front f{};
    box(out, Stuff::groove, f, {-0.45F, -0.01F, -0.20F}, {0.45F, 0.002F, 0.20F}, kNoBottom);
    for (const float z : {-0.20F, 0.16F}) {
        box(out, Stuff::cover_iron, f, {-0.45F, 0, z}, {0.45F, 0.014F, z + 0.04F}, kNoBottom);
    }
    for (int i = 0; i <= 14; ++i) {
        const float x = -0.45F + 0.0614F * static_cast<float>(i);
        box(out, Stuff::cover_iron, f, {x, 0, -0.16F}, {x + 0.03F, 0.012F, 0.16F}, kNoBottom);
    }
    return out;
}
Solid stud_tile() {
    Solid out;
    const Front f{};
    box(out, Stuff::stud_yellow, f, {-0.149F, -0.01F, -0.149F}, {0.149F, 0.003F, 0.149F}, kNoBottom);
    for (int j = 0; j < 6; ++j) {
        for (int i = 0; i < 6; ++i) {
            turned(out, Stuff::stud_yellow, f.moved(-0.125F + 0.05F * static_cast<float>(i), 0.003F, -0.125F + 0.05F * static_cast<float>(j)), {{0.0175F, 0}, {0.012F, 0.005F}, {0, 0.005F}}, 8, false);
        }
    }
    return out;
}
// In the gutter they lie close, as the wind leaves them; in the middle of the street one here and one there.
Solid fallen_leaves(std::uint32_t seed, std::uint32_t many, float wide, float deep) {
    Solid out;
    for (std::uint32_t i = 0; i < many; ++i) {
        const auto lot = [&](std::uint32_t kind) { return chance(seed * 977 + i, kind); };
        const float x = wide * (lot(1) - 0.5F), z = deep * lot(2) * lot(2), a = 6.28F * lot(3), half = 0.022F + 0.032F * lot(4), lift = 0.010F * lot(5);
        const Vec3 along{std::cos(a) * half, lift, std::sin(a) * half}, side{-std::sin(a) * half * 0.62F, 0.003F, std::cos(a) * half * 0.62F}, at{x, 0.011F + lift, z};
        face(out, Stuff::dead_leaves, {at - along, at - along * 0.3F + side, at + along * 0.35F + side * 0.9F, at + along, at + along * 0.35F - side * 0.9F, at - along * 0.3F - side});
    }
    return out;
}

// Studs where one steps off the kerb to cross: two rows that follow it, tile by tile along a line that is everywhere as far from the road.
void lay_studs(Stamp& studs, const Land& land) {
    constexpr double kTile = 0.3, kWalks = 15.5, kWide = 1.6, kReach = 25;
    const auto belongs = [&](Point place) {
        const double u = std::abs(dot(place - kCrossing, kAlongFlinders)), v = std::abs(dot(place - kCrossing, kAlongSwanston));
        return (std::abs(u - kWalks) < kWide || std::abs(v - kWalks) < kWide) && std::min(u, v) < kReach && land.under(place).stop > 1;
    };
    const auto away = [&](Point place) { return static_cast<double>(land.under(place).road); };
    const auto uphill = [&](Point place) {  // away from the road
        constexpr double kStep = 0.15;
        const Point way{away(place + Point{kStep, 0}) - away(place - Point{kStep, 0}), away(place + Point{0, kStep}) - away(place - Point{0, kStep})};
        return length(way) > 0.01 ? unit(way) : Point{};
    };
    for (const double row : {0.65, 0.95}) {
        const auto onto_line = [&](Point place) {
            for (int i = 0; i < 4; ++i) {
                place = place + uphill(place) * (row - away(place));
            }
            return place;
        };
        std::vector<Point> laid;
        const auto is_laid = [&](Point place) { return std::ranges::any_of(laid, [&](Point other) { return length(other - place) < kTile * 0.97; }); };
        const auto lay = [&](Point place) {
            const Point out = uphill(place);
            if (length(out) < 0.5 || std::abs(away(place) - row) > 0.02 || !belongs(place) || is_laid(place)) {
                return false;
            }
            laid.push_back(place);
            studs.stands.push_back({.at = on(place, land.height(place)), .turn = static_cast<float>(std::atan2(-out.x, -out.z))});
            return true;
        };
        for (double u = -kReach; u <= kReach; u += kTile) {
            for (double v = -kReach; v <= kReach; v += kTile) {
                const Point near_by = kCrossing + kAlongFlinders * u + kAlongSwanston * v;
                if (std::abs(away(near_by) - row) > kTile || !belongs(near_by)) {
                    continue;
                }
                const Point first = onto_line(near_by);
                if (!lay(first)) {
                    continue;
                }
                for (const double way : {-1.0, 1.0}) {
                    for (Point at = first;;) {
                        at = onto_line(at + right_of(uphill(at)) * (way * kTile));
                        if (!lay(at)) {
                            break;
                        }
                    }
                }
            }
        }
    }
}

// What people drop: a crumpled piece of paper, a cup that was trodden on, a flat receipt.
Solid litter() {
    Solid out;
    const Front f{};
    turned(out, Stuff::white_paint, f.moved(0.05F, 0.006F, 0.02F), {{0.012F, 0}, {0.034F, 0.012F}, {0.026F, 0.030F}, {0, 0.040F}}, 5, false);
    turned(out, Stuff::dead_leaves, {.at = f(-0.14F, 0.036F, 0.05F), .right = {0, 0, 1}, .up = {1, 0, 0}, .out = {0, 1, 0}}, {{0, 0}, {0.026F, 0}, {0.035F, 0.095F}}, 9);
    face(out, Stuff::white_paint, {{0.13F, 0.008F, -0.05F}, {0.13F, 0.009F, 0.04F}, {0.175F, 0.012F, 0.045F}, {0.175F, 0.008F, -0.045F}});
    return out;
}
void drop_litter(Town& to, const Land& land) {
    Stamp leaves{.name = "strewn leaves", .solid = fallen_leaves(9, 12, 4, 4), .stands = {}, .casts = false}, paper{.name = "litter", .solid = litter(), .stands = {}, .casts = false};
    constexpr int kHalf = 24;
    constexpr double kApart = 3.5;
    for (int i = -kHalf; i <= kHalf; ++i) {
        for (int j = -kHalf; j <= kHalf; ++j) {
            const auto lot = [&](std::uint32_t kind) { return chance(static_cast<std::uint32_t>((i + kHalf) * 64 + j + kHalf), 740 + kind); };
            const Point at = kCrossing + Point{(i + static_cast<double>(lot(0))) * kApart, (j + static_cast<double>(lot(1))) * kApart};
            const Land::Under under = land.under(at);
            const bool road = under.road < -0.4F, path = under.road > 0.6F && under.road < 6 && under.stop > 1 && std::abs(land.height(at) - land.level(at)) < 0.01;
            if (!road && !path) {
                continue;
            }
            const Vec3 place = on(at, road ? land.road_height(at) : land.height(at));
            if (road && lot(2) < 0.45F) {
                leaves.stands.push_back({.at = place, .turn = 6.28F * lot(3)});
            }
            if (lot(4) < (road ? 0.05F : 0.09F)) {
                paper.stands.push_back({.at = place, .turn = 6.28F * lot(5), .size = 0.8F + 0.4F * lot(6)});
            }
        }
    }
    to.stamps.push_back(std::move(leaves)), to.stamps.push_back(std::move(paper));
}

}  // namespace

std::vector<ShaftCover> covers_in(const Land& land) {
    std::vector<ShaftCover> out;
    std::uint32_t number = 0;
    for (const Roadway& road : land.roads()) {
        if (road.lanes == 0) {
            continue;
        }
        for (std::size_t i = 0; i + 1 < road.line.size(); ++i) {
            const Point way = unit(road.line[i + 1] - road.line[i]);
            for (double gone = 4; gone < length(road.line[i + 1] - road.line[i]); gone += 13) {
                ++number;
                const double aside = (static_cast<double>(chance(number, 700)) - 0.5) * (2 * road.half - 2.5);
                const Point at = road.line[i] + way * (gone + 6 * static_cast<double>(chance(number, 701))) + right_of(way) * aside;
                const Land::Under under = land.under(at);
                if (length(at - kCrossing) < kNearBy && under.road < -0.9F && under.tram > 0.7F && under.stop > 0.7F && chance(number, 702) < 0.7F) {
                    const bool round = chance(number, 703) < 0.7F;
                    out.push_back({at, round ? 0.36 : 0.33, round});
                }
            }
        }
    }
    return out;
}

void build_road_things(Town& to, const Land& land) {
    Stamp round{.name = "round covers", .solid = round_cover(), .stands = {}, .casts = false}, square{.name = "square covers", .solid = square_cover(), .stands = {}, .casts = false}, drains{.name = "drains", .solid = drain(), .stands = {}, .casts = false},
        studs{.name = "studs", .solid = stud_tile(), .stands = {}, .casts = false};
    std::array<Stamp, 3> leaves;
    for (std::uint32_t i = 0; i < 3; ++i) {
        leaves[i] = {.name = "fallen leaves", .solid = fallen_leaves(i + 1, 44, 1.6F, 0.55F), .stands = {}, .casts = false};
    }
    for (const ShaftCover& one : covers_in(land)) {
        (one.round ? round : square).stands.push_back({.at = on(one.at, land.road_height(one.at)), .turn = kGridTurn});
    }
    // Covers of cables and water in the footpath, in the grid of its slabs.
    for (int i = -12; i <= 12; ++i) {
        for (int j = -10; j <= 10; ++j) {
            const auto lot = [&](std::uint32_t kind) { return static_cast<double>(chance(static_cast<std::uint32_t>(i * 64 + j + 4000), 710 + kind)); };
            const Point at = in_grid(i * 9 + 7 * lot(0), j * 9 + 7 * lot(1));
            const Land::Under under = land.under(at);
            if (under.road > 1.2F && under.road < 7 && under.square > 1 && under.stop > 1 && lot(2) < 0.45 && std::abs(land.height(at) - land.level(at)) < 0.01) {
                square.stands.push_back({.at = on(at, land.height(at)), .turn = kGridTurn});
            }
        }
    }
    std::uint32_t number = 0;
    for (const Roadway& road : land.roads()) {
        if (road.lanes == 0) {
            continue;
        }
        for (std::size_t i = 0; i + 1 < road.line.size(); ++i) {
            const Point way = unit(road.line[i + 1] - road.line[i]);
            for (double gone = 0.7; gone < length(road.line[i + 1] - road.line[i]); gone += 1.6) {
                const Point at = road.line[i] + way * gone;
                if (length(at - kCrossing) > kNearBy) {
                    continue;
                }
                for (const double side : {-1.0, 1.0}) {
                    ++number;
                    const auto kerb = kerb_from(land, at, right_of(way) * side, road.half + 4);
                    if (!kerb || land.under(*kerb).stop < 2) {
                        continue;
                    }
                    const Point out = right_of(way) * side;
                    const auto turn = static_cast<float>(std::atan2(-out.x, -out.z));  // its back looks to the kerb
                    if (number % 34 < 2) {
                        const Point place = *kerb - out * 0.22;
                        drains.stands.push_back({.at = on(place, land.road_height(place)), .turn = turn});
                    } else if (chance(number, 720) < 0.5F) {
                        const Point place = *kerb - out * 0.03;
                        leaves[number % 3].stands.push_back({.at = on(place, land.road_height(place) + 0.004), .turn = turn});
                    }
                }
            }
        }
    }
    lay_studs(studs, land), drop_litter(to, land);
    // Farther than some steps away a tile of studs is a tile.
    const engine::Shape& tile = studs.solid.of(Stuff::stud_yellow);
    constexpr std::size_t kTileAlone = 30;  // corners of its triangles: a box without its bottom
    constexpr float kStudHigh = 0.005F;
    studs.levels[Stuff::stud_yellow] = {.triangles = {tile.triangles.begin(), tile.triangles.begin() + kTileAlone}, .levels = {{.first = 0, .count = kTileAlone, .error = kStudHigh, .seen = kStudHigh}}, .middle = {}, .half = {0.15F, 0.01F, 0.15F}};
    for (Stamp* const stamp : {&round, &square, &drains, &studs, leaves.data(), &leaves[1], &leaves[2]}) {
        to.stamps.push_back(std::move(*stamp));
    }
}

}  // namespace street

// What belongs to the trams: poles at the kerb, the wires over the tracks and what holds them, the two stops, and the posts and lights at the crossing. Tracks and platforms come
// from the map; where poles stand is by rule, for no data has them.
#include <algorithm>
#include <array>
#include <cmath>

#include "engine/tools/smooth_street/land.hpp"
#include "engine/tools/smooth_street/letters.hpp"
#include "engine/tools/smooth_street/signs.hpp"
#include "engine/tools/smooth_street/town.hpp"
#include "engine/tools/smooth_street/trim.hpp"

namespace street {

namespace {

constexpr double kWireHigh = 5.6, kHolderHigh = 7.0;  // over the road

Vec3 over(const Land& land, Point p, double high) { return {static_cast<float>(p.x), static_cast<float>(land.road_height(p) + high), static_cast<float>(p.z)}; }

// A wire that hangs through by `sag` in its middle. From `rod` metres on, for so many metres, it is a rod in black and yellow that keeps the current from the pole.
void hang(Solid& to, Vec3 a, Vec3 b, float sag, float radius, float rod = 0, float rod_long = 0) {
    constexpr int kParts = 12;
    const auto at = [&](float t) { return a + (b - a) * t + Vec3{0, -4 * sag * t * (1 - t), 0}; };
    std::vector<Vec3> path;
    for (int i = 0; i <= kParts; ++i) {
        path.push_back(at(static_cast<float>(i) / kParts));
    }
    bars(to, Stuff::wire, path, radius, 4);
    constexpr int kStripes = 8;
    const float whole = length(b - a);
    for (const bool other_end : {false, true}) {
        for (int i = 0; rod_long > 0 && i < kStripes; ++i) {
            const float t = (rod + rod_long * static_cast<float>(i) / kStripes) / whole, u = (rod + rod_long * static_cast<float>(i + 1) / kStripes) / whole;
            bar(to, i % 2 == 0 ? Stuff::yellow_line : Stuff::black, at(other_end ? 1 - t : t), at(other_end ? 1 - u : u), 0.03F, 6);
        }
    }
}

Solid pole(bool lamp) {
    Solid out;
    const Front f{};
    turned(out, Stuff::black, f, {{0.24F, -0.4F}, {0.24F, 0.7F}, {0.2F, 0.75F}}, 14);
    turned(out, Stuff::pole_concrete, f, {{0.2F, 0.7F}, {0.18F, 4.0F}, {0.14F, 9.2F}, {0, 9.25F}}, 14);
    for (const float y : {3.1F, 6.9F, 8.6F}) {
        turned(out, Stuff::dark_steel, f, {{0.16F, y}, {0.21F, y + 0.02F}, {0.21F, y + 0.16F}, {0.16F, y + 0.18F}}, 14);
    }
    if (lamp) {  // its arm reaches over the road
        bars(out, Stuff::steel, std::array{f(0, 8.7F, 0), f(0, 9.5F, 0.7F), f(0, 9.75F, 1.7F), f(0, 9.7F, 2.6F)}, 0.04F, 6);
        box(out, Stuff::dark_steel, f.moved(0, 9.66F, 2.9F), {-0.17F, 0, -0.4F}, {0.17F, 0.14F, 0.4F});
        box(out, Stuff::lamp_glass, f.moved(0, 9.66F, 2.9F), {-0.13F, -0.03F, -0.33F}, {0.13F, 0, 0.33F}, kNoTop);
    }
    return out;
}

Solid traffic_light() {
    Solid out;
    const Front f{};
    turned(out, Stuff::dark_steel, f, {{0.07F, -0.2F}, {0.06F, 3.3F}, {0, 3.35F}}, 10);
    const Front head = f.moved(0, 2.35F, 0.12F);
    box(out, Stuff::black, head, {-0.28F, -0.1F, -0.02F}, {0.28F, 1.05F, 0.02F});
    box(out, Stuff::black, head, {-0.15F, 0, 0}, {0.15F, 0.95F, 0.16F});
    for (int i = 0; i < 3; ++i) {
        const Front eye = head.moved(0, 0.17F + 0.3F * static_cast<float>(i), 0.16F);
        const Front lying{eye.at, f.right, f.out, f.up * -1};
        turned(out, i == 2 ? Stuff::red_light : Stuff::black, lying, {{0.105F, 0.01F}, {0, 0.02F}}, 14);
        turned(out, Stuff::black, lying, {{0.125F, 0}, {0.12F, 0.16F}}, 14, true, 0.0F, 1.0F);
    }
    box(out, Stuff::yellow_line, f.moved(0, 1.0F, 0.07F), {-0.06F, 0, 0}, {0.06F, 0.2F, 0.08F}, kNoBack);
    return out;
}

Solid bollard() {
    Solid out;
    turned(out, Stuff::steel, Front{}, {{0.085F, -0.1F}, {0.085F, 0.86F}, {0.07F, 0.89F}, {0, 0.9F}}, 12);
    turned(out, Stuff::black, Front{}, {{0.088F, 0.74F}, {0.088F, 0.79F}}, 12);
    return out;
}

// A roof of glass on posts, seats, and a board with the stop's name.
void shelter(Solid& to, const Front& f, float wide, float deep, std::string_view name) {
    constexpr float kHigh = 2.65F;
    for (float x = 0.3F; x < wide; x += 3.2F) {
        bar(to, Stuff::dark_steel, f(x, -0.2F, 0.15F), f(x, kHigh, 0.15F), 0.05F);
        bar(to, Stuff::dark_steel, f(x, kHigh - 0.1F, 0), f(x, kHigh + 0.12F, deep), 0.045F);
        if (x + 3 < wide) {
            box(to, Stuff::square_glass, f, {x + 0.1F, 0.3F, 0.13F}, {x + 3.1F, 2.1F, 0.16F});
            box(to, Stuff::steel, f, {x + 0.4F, 0.45F, 0.3F}, {x + 2.6F, 0.5F, 0.75F}), box(to, Stuff::dark_steel, f, {x + 0.5F, 0, 0.45F}, {x + 0.56F, 0.45F, 0.6F}, kNoBottom), box(to, Stuff::dark_steel, f, {x + 2.4F, 0, 0.45F}, {x + 2.46F, 0.45F, 0.6F}, kNoBottom);
        }
    }
    box(to, Stuff::zinc, f, {0, kHigh + 0.1F, -0.1F}, {wide, kHigh + 0.18F, deep});
    box(to, Stuff::dark_steel, f, {0, kHigh + 0.02F, deep}, {wide, kHigh + 0.24F, deep + 0.05F});
    box(to, Stuff::lamp_glass, f, {0.5F, kHigh + 0.06F, deep * 0.5F - 0.05F}, {wide - 0.5F, kHigh + 0.1F, deep * 0.5F + 0.05F}, kNoTop);
    box(to, Stuff::green_iron, f, {wide / 2 - 2.4F, kHigh - 0.28F, deep + 0.02F}, {wide / 2 + 2.4F, kHigh + 0.02F, deep + 0.07F});
    write(to, Stuff::sign_white, f.moved(wide / 2, kHigh - 0.2F, deep + 0.07F), name, 0.15F, 0.005F);
}

}  // namespace

void build_tramway(Town& to, const Land& land) {
    Built wires{.name = "wires", .solid = {}, .casts = false};
    Solid& s = wires.solid;
    const auto close = [](Point p) { return std::abs(dot(p, kAlongFlinders)) < 285 && dot(p, kAlongSwanston) > -225 && dot(p, kAlongSwanston) < 290; };
    // A contact wire over the middle of each track, close enough to follow the ground.
    for (const Line& track : land.tracks()) {
        for (std::size_t i = 0; i + 1 < track.size(); ++i) {
            const double whole = length(track[i + 1] - track[i]);
            const int parts = std::max(1, static_cast<int>(whole / 15));
            for (int k = 0; k < parts; ++k) {
                const Point a = track[i] + (track[i + 1] - track[i]) * (static_cast<double>(k) / parts), b = track[i] + (track[i + 1] - track[i]) * (static_cast<double>(k + 1) / parts);
                if (close(a) && close(b)) {
                    bar(s, Stuff::wire, over(land, a, kWireHigh), over(land, b, kWireHigh), 0.011F, 4);
                }
            }
        }
    }
    // Pairs of poles at the kerbs, with a wire across from which the others hang. None within the crossing.
    Stamp poles{.name = "poles", .solid = pole(false), .stands = {}}, lamps{.name = "lamp posts", .solid = pole(true), .stands = {}};
    const auto pair = [&](Point middle, Point way, bool lamp) {
        const Point aside = right_of(way);
        std::array<Point, 2> feet;
        for (const int side : {0, 1}) {
            const double sign_ = side == 0 ? 1 : -1;
            double away = 3;
            while (away < 26 && land.to_road(middle + aside * (sign_ * away)) < 0.75) {
                away += 0.25;
            }
            feet[static_cast<std::size_t>(side)] = middle + aside * (sign_ * away);
            const Point foot = feet[static_cast<std::size_t>(side)], into = aside * -sign_;
            (lamp ? lamps : poles).stands.push_back({.at = {static_cast<float>(foot.x), static_cast<float>(land.height(foot)), static_cast<float>(foot.z)}, .turn = static_cast<float>(std::atan2(into.x, into.z))});
            if (lamp) {
                const Point light = foot + into * 2.9;
                to.lamps.push_back({.at = engine::Place{} + Vec3{static_cast<float>(light.x), static_cast<float>(land.height(foot)) + 9.5F, static_cast<float>(light.z)}, .light = {20, 15, 9}, .reach = 26});
            }
        }
        const Vec3 a = over(land, feet[0], kHolderHigh + 0.2), b = over(land, feet[1], kHolderHigh + 0.2);
        hang(s, a, b, 0.75F, 0.009F, 1.4F, 1.3F);
    };
    constexpr double kApart = 31;
    for (const double u : {-27.0, 27.0}) {
        for (int i = 0; i < 8; ++i) {
            const double at = u + (u < 0 ? -kApart : kApart) * i;
            pair(in_grid(at, -12.4 + (at > 0 ? 0.3 : 0.2)), kAlongFlinders, i % 2 == 0);
        }
    }
    for (const double v : {-34.0, 14.0}) {
        for (int i = 0; i < 8; ++i) {
            const double at = v + (v < 0 ? -kApart : kApart) * i;
            if (at < 275) {
                pair(in_grid(at < 0 ? 7.1 : 3.8, at), kAlongSwanston, i % 2 == 0);
            }
        }
    }
    // Over the crossing wires go from corner to corner and hold all four lines.
    const std::array corners{in_grid(-23, 0.6), in_grid(25, 1), in_grid(24.5, -28.5), in_grid(-9.2, -27.5)};
    for (std::size_t i = 0; i < 4; ++i) {
        const Point p = corners[i], into = unit(in_grid(5, -12.5) - p);
        poles.stands.push_back({.at = {static_cast<float>(p.x), static_cast<float>(land.height(p)), static_cast<float>(p.z)}, .turn = static_cast<float>(std::atan2(into.x, into.z))});
        const Vec3 a = over(land, p, 8.4), b = over(land, corners[(i + 1) % 4], 8.4), c = over(land, corners[(i + 2) % 4], 8.4);
        hang(s, a, b, 1.0F, 0.010F, 2.5F, 2.0F);
        if (i < 2) {
            hang(s, a, c, 2.0F, 0.010F, 3.5F, 2.0F);
        }
        // Two blue signs on each, with the streets' names.
        for (const bool along : {true, false}) {
            const Point way = along ? kAlongFlinders : kAlongSwanston;
            const Front f{over(land, p, 3.45 + (along ? 0.0 : 0.3)), {static_cast<float>(way.x), 0, static_cast<float>(way.z)}, {0, 1, 0}, {static_cast<float>(-way.z), 0, static_cast<float>(way.x)}};
            const float from = i == 0 || i == 3 ? 0.2F : -1.5F;
            box(s, Stuff::sign_blue, f, {from, 0, -0.015F}, {from + 1.3F, 0.22F, 0.015F});
            const auto words = sign(along ? "street along" : "street across");
            write(s, Stuff::sign_white, f.moved(from + 0.65F, 0.06F, 0.016F), words, 0.11F, 0), write(s, Stuff::sign_white, f.turned_left(3.14159265F).moved(-from - 0.65F, 0.06F, 0.016F), words, 0.11F, 0);
        }
    }
    Stamp lights{.name = "traffic lights", .solid = traffic_light(), .stands = {}};
    for (const auto& [u, v, turn] : {std::array{-15.0, 1.2, 0.0}, {23.5, 1.2, 0.0}, {23.5, -27.5, 3.14159}, {-8.5, -27.0, 3.14159}, {-15.5, -1.0, -1.5708}, {24, -26.0, 1.5708}, {-9.5, -25.5, -1.5708}, {24.5, 0.0, 1.5708}}) {
        const Point p = in_grid(u, v);
        const double grid = std::atan2(kAlongSwanston.x, kAlongSwanston.z);
        lights.stands.push_back({.at = {static_cast<float>(p.x), static_cast<float>(land.height(p)), static_cast<float>(p.z)}, .turn = static_cast<float>(grid + turn)});
    }
    to.stamps.push_back(std::move(poles)), to.stamps.push_back(std::move(lamps)), to.stamps.push_back(std::move(lights));
    // The shelters, where their roofs were measured.
    Built stops{.name = "tram stops", .solid = {}};
    const auto level = [&](double u, double v) { return land.height(in_grid(u, v)) + kStopHigh - kKerbHigh; };
    shelter(stops.solid, front_along(in_grid(-75.7, -13.4), in_grid(-59.2, -13.4), level(-67, -12)), 16.5F, 2.6F, sign("stop west"));
    shelter(stops.solid, front_along(in_grid(-52.9, -13.3), in_grid(-36.2, -13.3), level(-44, -12)), 16.7F, 2.6F, sign("stop west"));
    for (const double v : {58.0, 82.0}) {
        shelter(stops.solid, front_along(in_grid(-2.3, v), in_grid(-2.3, v + 20), level(-1.5, v + 10)), 20, 1.7F, sign("stop south"));
    }
    to.built.push_back(std::move(stops)), to.built.push_back(std::move(wires));
}

void build_bollards(Town& to, const MapCut& cut, const Land& land) {
    Stamp bollards{.name = "bollards", .solid = bollard(), .stands = {}};
    for (const Piece& piece : cut.pieces) {
        if (piece.kind == "Bollard" && std::abs(dot(piece.at, kAlongFlinders)) < 280 && dot(piece.at, kAlongSwanston) > -220 && dot(piece.at, kAlongSwanston) < 130) {
            if (is_where_one_crosses(piece.at)) {
                continue;  // the city counts some there, but one has to get through
            }
            bollards.stands.push_back({.at = {static_cast<float>(piece.at.x), static_cast<float>(land.height(piece.at)), static_cast<float>(piece.at.z)}});
        }
    }
    to.stamps.push_back(std::move(bollards));
}

}  // namespace street

// What lies behind the station's fronts: the concourse with its tin roof along Swanston Street, and the long roofs over the platforms.
#include <algorithm>
#include <array>
#include <cmath>

#include "engine/tools/smooth_street/station.hpp"

namespace street {

namespace {

Vec3 at(double u, double v, double y) { return spot(u, v, y); }

// A roof with four slopes over a right-angled plan, its eaves standing out.
void hip(Solid& to, Stuff stuff, double u0, double v0, double u1, double v1, double eaves, double top, double out) {
    u0 -= out, v0 -= out, u1 += out, v1 += out;
    const double half = std::min(u1 - u0, v1 - v0) / 2;
    const bool deep = v1 - v0 > u1 - u0;
    const Vec3 a = at(u0, v0, eaves), b = at(u1, v0, eaves), c = at(u1, v1, eaves), d = at(u0, v1, eaves);
    const Vec3 e = deep ? at((u0 + u1) / 2, v0 + half, top) : at(u0 + half, (v0 + v1) / 2, top), g = deep ? at((u0 + u1) / 2, v1 - half, top) : at(u1 - half, (v0 + v1) / 2, top);
    if (deep) {
        face(to, stuff, {b, a, e}), face(to, stuff, {c, b, e, g}), face(to, stuff, {d, c, g}), face(to, stuff, {a, d, g, e});
    } else {
        face(to, stuff, {b, a, e, g}), face(to, stuff, {c, b, g}), face(to, stuff, {d, c, g, e}), face(to, stuff, {a, d, e});
    }
    for (const auto& [p, q] : {std::pair{a, b}, {b, c}, {c, d}, {d, a}}) {  // the underside of the eaves
        bar(to, Stuff::canopy_edge, p, q, 0.09F, 4);
    }
    face(to, Stuff::hall_dark, {a, b, c, d});
}

// The hall along Swanston Street: 105 m long, measured from 10.4 to 18 m. Under its roof are shops with a yellow board over them, and wide openings to the platforms.
void hall(Solid& to, const Land& land) {
    constexpr double kEast = -11.3, kWest = -31.4, kNorth = 32.2, kSouth = 128;
    constexpr double kEaves = 13.7, kTop = 17.6;
    hip(to, Stuff::roof_tin, kWest, kNorth, kEast, kSouth, kEaves, kTop, 1.0);
    hip(to, Stuff::roof_tin, -21.4, 23.6, kEast, kNorth + 1.5, kEaves - 0.15, 15.2, 0.8);
    const auto side = [&](Point from, Point into, bool street) {
        const auto wide = static_cast<float>(length(into - from));
        const int bays = std::max(1, static_cast<int>(wide / 5.2F));
        const float step = wide / static_cast<float>(bays);
        for (int i = 0; i < bays; ++i) {
            const Point a = from + unit(into - from) * static_cast<double>(static_cast<float>(i) * step), b = a + unit(into - from) * static_cast<double>(step);
            const double foot = std::min(land.height(a), land.height(b));
            const Front f = front_along(a, b, foot);
            const auto high = static_cast<float>(kEaves - foot);
            box(to, Stuff::render_plain, f, {-0.25F, -1, -0.45F}, {0.25F, high, 0.06F}, kNoBottom | kNoTop);
            box(to, Stuff::canopy_edge, f, {0.25F, high - 1.15F, -0.3F}, {step - 0.25F, high - 0.2F, 0.0F}, kNoTop | kNoSides);
            box(to, Stuff::green_iron, f, {0.25F, high - 1.3F, -0.34F}, {step - 0.25F, high - 1.15F, 0.05F}, kNoSides);
            const bool open = street && i % 4 == 2;
            if (!open) {
                const Hole hole{0.25F, step - 0.25F, 0.45F, high - 1.3F};
                box(to, Stuff::base_stone, f, {0.25F, -1, -0.3F}, {step - 0.25F, 0.45F, 0}, kNoBottom | kNoSides);
                sash(to, f, hole, {.frame = Stuff::green_iron, .glass = i % 2 == 0 ? Stuff::window_lit : Stuff::station_glass, .columns = 3, .rows = 2, .back = 0.25F});
            }
        }
    };
    side(in_grid(kEast, kSouth), in_grid(kEast, 23.5), true);
    side(in_grid(kEast, 23.5), in_grid(-21.4, 23.5), true);
    side(in_grid(kWest, kSouth), in_grid(kEast, kSouth), false);
    const auto level = [&](double u, double v) { return land.height(in_grid(u, v)) + 0.03; };
    for (double v = 23.5; v < kSouth - 1; v += 10.45) {  // its floor follows the street
        const double w = v + 10.45, u = v < kNorth ? -21.4 : -66;
        face(to, Stuff::paving, {at(u, w, level(kEast, w)), at(kEast, w, level(kEast, w)), at(kEast, v, level(kEast, v)), at(u, v, level(kEast, v))});
    }
    for (double v = 38; v < 126; v += 9) {
        for (const double u : {-20.0, -28.0}) {
            const Point p = in_grid(u, v);
            turned(to, Stuff::green_iron, {at(u, v, land.height(p)), {1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, {{0.2F, 0}, {0.13F, 0.4F}, {0.11F, 3.2F}, {0.3F, 4.3F}}, 10);
            box(to, Stuff::lamp_glass, {at(u + 4, v, kEaves - 0.1), {1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, {-0.8F, 0, -0.15F}, {0.8F, 0.08F, 0.15F}, kNoTop);
        }
    }
}

// The concourse over the tracks, west of the hall: a flat roof at 15.2 m, and five low gables on its edge where the stairs go down.
void concourse(Solid& to) {
    const Line plan = tidy({in_grid(-31.4, 32), in_grid(-51, 31.9), in_grid(-51, 12.7), in_grid(-83.3, 12.7), in_grid(-83.3, 16.4), in_grid(-70.8, 16.4), in_grid(-66, 20.9), in_grid(-66.2, 112), in_grid(-58, 122), in_grid(-38.4, 127.4), in_grid(-31.4, 123)});
    constexpr double kFloor = 9.2, kRoof = 15.2;
    lid(to, Stuff::roof, plan, {}, kRoof);
    lid(to, Stuff::hall_dark, plan, {}, kRoof - 0.8, false);
    for (const auto& [low, high, stuff] : {std::tuple{kRoof - 0.8, kRoof + 0.25, Stuff::canopy_edge}, {kFloor - 0.9, kFloor + 1.2, Stuff::base_stone}}) {
        walls(to, stuff, plan, low, high);
    }
    lid(to, Stuff::paving, plan, {}, kFloor);
    for (std::size_t i = 0; i < plan.size(); ++i) {
        const Point a = plan[i], b = plan[(i + 1) % plan.size()];
        const auto wide = static_cast<float>(length(b - a));
        const Front f = front_along(a, b, kFloor + 1.2);
        pane(to, Stuff::square_glass, f, {0, wide, 0, static_cast<float>(kRoof - 0.8 - kFloor - 1.2)}, 0.15F);
        for (float x = 0; x < wide; x += 2.4F) {
            box(to, Stuff::dark_steel, f, {x, 0, -0.15F}, {x + 0.08F, static_cast<float>(kRoof - 2 - kFloor), 0.02F}, kNoBottom | kNoTop | kNoBack);
        }
    }
    for (const double v : {33.0, 48.8, 70.0, 87.4, 107.3}) {
        hip(to, Stuff::roof_tin, -79, v - 2.9, -64, v + 2.9, kRoof - 1.2, kRoof + 0.8, 0.3);
    }
}

// The roofs over the platforms in the open: long and low, on a row of iron posts. Their edges were measured.
void platform_roofs(Solid& to) {
    constexpr double kEaves = 8.9, kTop = 10.3;
    struct Roof {
        double v0, v1, far, bend;  // its two edges at the concourse, how far it goes to the west, and how much it has turned to the north by there
    };
    for (const Roof& roof : {Roof{28.5, 37.5, -181.6, -0.6}, {44.9, 52.8, -181.5, -1.3}, {64.2, 75.6, -181.9, -3.5}, {83.9, 91.8, -182.0, -9.3}, {103.0, 112.1, -196, -13.5}}) {
        constexpr int kPieces = 12;
        const auto edge = [&](int i, double v, double y) {
            const double t = static_cast<double>(i) / kPieces;
            return at(std::lerp(-66.2, roof.far, t), v + roof.bend * t * t, y);
        };
        const double middle = (roof.v0 + roof.v1) / 2;
        for (int i = 0; i < kPieces; ++i) {
            face(to, Stuff::roof_tin, {edge(i, roof.v0, kEaves), edge(i + 1, roof.v0, kEaves), edge(i + 1, middle, kTop), edge(i, middle, kTop)});
            face(to, Stuff::roof_tin, {edge(i + 1, roof.v1, kEaves), edge(i, roof.v1, kEaves), edge(i, middle, kTop), edge(i + 1, middle, kTop)});
            face(to, Stuff::hall_dark, {edge(i + 1, roof.v0, kEaves - 0.05), edge(i, roof.v0, kEaves - 0.05), edge(i, roof.v1, kEaves - 0.05), edge(i + 1, roof.v1, kEaves - 0.05)});
            bar(to, Stuff::canopy_edge, edge(i, roof.v0, kEaves), edge(i + 1, roof.v0, kEaves), 0.14F, 4), bar(to, Stuff::canopy_edge, edge(i, roof.v1, kEaves), edge(i + 1, roof.v1, kEaves), 0.14F, 4);
            const Vec3 foot = edge(i, middle, kPlatformHigh);
            turned(to, Stuff::green_iron, {foot, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, {{0.18F, 0}, {0.12F, 0.3F}, {0.11F, 2.6F}, {0.3F, 3.6F}}, 8);
        }
    }
}

}  // namespace

void build_sheds(Solid& to, const Land& land) {
    hall(to, land);
    concourse(to);
    platform_roofs(to);
}

}  // namespace street

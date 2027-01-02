// The long front of the station along Flinders Street: shops under a veranda, and three storeys of brick between piers of render.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>

#include "engine/tools/smooth_street/fronts.hpp"
#include "engine/tools/smooth_street/letters.hpp"
#include "engine/tools/smooth_street/sight.hpp"
#include "engine/tools/smooth_street/signs.hpp"
#include "engine/tools/smooth_street/station.hpp"

namespace street {

namespace {

constexpr float kFirst = 5.6F, kSecond = 10.0F, kThird = 14.1F;  // floors, over the station's level
constexpr float kHigh = 17.9F, kTop = 19.0F;                       // the cornice's foot, and the measured roof

struct Part {  // of the front, from east to west: where it begins and ends along the street, and how far it stands from the street's line
    double from, into, v;
    bool tower;
};
constexpr std::array<Part, 15> kParts{{{-51.0, -63.5, 2.5, false}, {-63.5, -99.4, 1.7, false}, {-99.4, -111.8, 2.4, false}, {-111.8, -119.9, 1.3, true}, {-119.9, -133.0, 1.6, false}, {-133.0, -141.2, 1.3, true},
                                         {-141.2, -153.7, 2.1, false}, {-153.7, -189.7, 0.9, false}, {-189.7, -202.4, 1.5, false}, {-202.4, -209.5, 1.1, true}, {-209.5, -222.6, 1.35, false}, {-222.6, -232.4, 0.7, true},
                                         {-232.4, -245.0, 1.2, false}, {-245.0, -253.1, 0.8, true}, {-253.1, -277.3, 0.55, false}}};

const Sash kSash{.frame = Stuff::render_plain, .glass = Stuff::station_glass, .columns = 2, .rows = 3, .back = 0.28F, .wide = 0.08F};

void storey(Solid& to, const Front& f, float wide, float high, std::span<const Hole> holes, int columns) {
    pierced(to, Stuff::station_brick, Stuff::render_plain, f, wide, high, holes, 0.3F);
    for (const Hole& hole : holes) {
        Sash own = kSash;
        own.columns = columns;
        sash(to, f, hole, own);
        sill(to, Stuff::render_plain, f, hole, 0.18F, 0.18F);
        if (hole.rise > 0) {
            arch_band(to, Stuff::render_plain, f, hole, 0.34F, 0.12F, 7);
        } else {
            slab(to, Stuff::render_plain, f, hole.left - 0.15F, hole.right + 0.15F, hole.high, hole.high + 0.34F, 0.12F);
        }
    }
}

// One bay between two piers. Its foot is the first floor.
void bay(Solid& to, const Front& f, float wide) {
    const float middle = wide / 2, half = std::min(1.45F, wide / 2 - 0.8F);
    const float one = half * 0.44F;
    const std::array<Hole, 2> first{{{middle - half, middle - half + 2 * one, 0.95F, 3.5F}, {middle + half - 2 * one, middle + half, 0.95F, 3.5F}}};
    storey(to, f.moved(0, kFirst, 0), wide, kSecond - kFirst, first, 2);
    storey(to, f.moved(0, kSecond, 0), wide, kThird - kSecond, std::array{Hole{middle - half, middle + half, 0.75F, 3.35F, 0.75F}}, 4);
    const std::array<Hole, 3> third{{{middle - half, middle - half + 1.25F * one, 0.8F, 2.75F}, {middle - 0.62F * one, middle + 0.62F * one, 0.8F, 2.75F}, {middle + half - 1.25F * one, middle + half, 0.8F, 2.75F}}};
    storey(to, f.moved(0, kThird, 0), wide, kHigh - kThird, third, 1);
    for (const float y : {kSecond, kThird}) {
        slab(to, Stuff::render_plain, f, 0, wide, y - 0.25F, y + 0.2F, 0.16F);
    }
    slab(to, Stuff::render_plain, f, 0, wide, kHigh - 0.75F, kHigh, 0.14F);
}

void tower(Solid& to, const Front& f, float wide) {
    constexpr float kPier = 1.35F;
    const float middle = wide / 2, half = wide / 2 - kPier - 0.45F;
    storey(to, f.moved(0, kFirst, 0), wide, kSecond - kFirst, std::array{Hole{middle - half, middle + half, 0.95F, 3.5F}}, 4);
    storey(to, f.moved(0, kSecond, 0), wide, kHigh - kSecond, std::array{Hole{middle - half, middle + half, 0.75F, 2.2F + half, half}, Hole{middle - half, middle + half, 5.1F, 7.0F}}, 4);
    for (const float x : {0.0F, wide - kPier}) {
        slab(to, Stuff::render, f, x, x + kPier, kFirst, kHigh - 0.9F, 0.3F);
        slab(to, Stuff::render_plain, f, x - 0.06F, x + kPier + 0.06F, kHigh - 0.9F, kHigh, 0.42F);
    }
    slab(to, Stuff::render_plain, f, 0, wide, kSecond - 0.25F, kSecond + 0.25F, 0.36F);
    slab(to, Stuff::render_plain, f, kPier, wide - kPier, kSecond + 4.4F, kSecond + 4.9F, 0.22F);
}

// A poster in its case, its middle at the front's place. What it shows is made up.
void poster(Solid& to, const Front& f, std::uint32_t seed) {
    constexpr std::array<std::array<Stuff, 2>, 5> kPapers{{{Stuff::sign_red, Stuff::sign_white}, {Stuff::sign_blue, Stuff::sign_yellow}, {Stuff::sign_white, Stuff::black}, {Stuff::sign_yellow, Stuff::black}, {Stuff::sign_green, Stuff::sign_white}}};
    const auto& [paper, ink] = kPapers[static_cast<std::size_t>(chance(seed, 60) * 4.99F)];
    box(to, Stuff::dark_steel, f, {-0.36F, -0.52F, 0}, {0.36F, 0.52F, 0.05F}, kNoBack), box(to, paper, f, {-0.32F, -0.48F, 0.05F}, {0.32F, 0.48F, 0.053F}, kNoBack);
    write(to, ink, f.moved(0, 0.26F, 0.053F), posters()[static_cast<std::size_t>(chance(seed, 61) * 0.999F * static_cast<float>(posters().size()))], 0.10F, 0.002F);
    for (int i = 0; i < 3; ++i) {  // lines too small to read, and a shape above them
        const float y = -0.40F + 0.06F * static_cast<float>(i);
        box(to, ink, f, {-0.25F, y, 0.053F}, {0.25F - 0.3F * chance(seed + static_cast<std::uint32_t>(i), 62), y + 0.02F, 0.055F}, kNoBack);
    }
    turned(to, ink, {.at = f(0.10F * (chance(seed, 63) - 0.5F), 0, 0.053F), .right = f.right, .up = f.out, .out = f.up * -1}, {{0.15F, 0}, {0.15F, 0.002F}, {0, 0.002F}}, 20);
}

// Shops between piers of bluestone, and over their veranda a row of low windows as high as the falling street leaves room for.
void shops(Solid& to, const Front& f, float wide, float foot, int bays, float pier, std::uint32_t seed) {
    constexpr float kShop = 3.35F;
    const float step = wide / static_cast<float>(bays), over = foot + 4.1F;
    FrontStyle how;
    how.wall = Stuff::base_stone;
    for (int i = 0; i < bays; ++i) {
        const std::uint32_t own = seed * 31 + static_cast<std::uint32_t>(i);
        const float x = static_cast<float>(i) * step, left = x + pier / 2, right = x + step - pier / 2;
        for (const auto& [from, into] : {std::pair{x, left}, {right, x + step}}) {
            box(to, Stuff::base_stone, f, {from, foot - 0.8F, -0.6F}, {into, foot + kShop, 0.05F}, kNoBack | kNoBottom);
        }
        box(to, Stuff::base_stone, f, {left, foot - 0.8F, -0.6F}, {right, foot + 0.02F, 0}, kNoBack | kNoBottom | kNoSides);
        shop_front(to, f.moved(left, foot, 0), {.wide = right - left, .high = kShop + 0.3F, .name = small_shops()[static_cast<std::size_t>(chance(own, 64) * 0.999F * static_cast<float>(small_shops().size()))], .seed = own}, how);
        if (chance(own, 65) < 0.7F) {
            poster(to, f.moved(x + step, foot + 1.55F, 0.05F), own);
        }
        // The wall above, in courses, and a window in each bay.
        const float room = kFirst - 0.25F - over, half = std::min((right - left) / 2, 1.5F), middle = x + step / 2;
        const Front wall = f.moved(x, over - 0.75F, 0);
        const Hole hole{middle - x - half, middle - x + half, 1.05F, 0.75F + std::min(room, 2.6F), std::min(0.45F, room * 0.3F)};
        pierced(to, Stuff::render, Stuff::render_plain, wall, step, kFirst - over + 0.75F, std::array{hole}, 0.3F);
        sash(to, wall, hole, {.frame = Stuff::green_iron, .glass = Stuff::station_glass, .columns = 4, .rows = room > 2 ? 2 : 1, .back = 0.28F});
        arch_band(to, Stuff::render_plain, wall, hole, 0.22F, 0.10F, 5);
        slab(to, Stuff::render, f, x - pier / 2, x + pier / 2, over - 0.2F, kFirst - 0.2F, 0.14F);
        streaks(to, f, left, right, kFirst - 0.2F, 0.9F, 0.016F);
        if (i % 2 == 0) {  // rain from the roof goes down here
            bar(to, Stuff::green_iron, f(x + pier / 2 + 0.1F, kHigh - 0.8F, 0.11F), f(x + pier / 2 + 0.1F, over - 0.3F, 0.11F), 0.055F, 8);
        }
    }
    slab(to, Stuff::render_plain, f, 0, wide, kFirst - 0.22F, kFirst + 0.12F, 0.22F);
}

// A roof over the footpath on brackets, as its outline was measured: as deep as the footpath but for a metre.
void veranda(Solid& to, const Front& f, float wide, float foot, float deep) {
    const float low = foot + 3.35F;
    box(to, Stuff::hall_dark, f, {0, low, 0}, {wide, low + 0.12F, deep - 0.1F}, kNoBack | kNoTop | kNoSides);
    box(to, Stuff::roof_tin, f, {0, low + 0.12F, 0}, {wide, low + 0.35F, deep - 0.1F}, kNoBack | kNoBottom);
    box(to, Stuff::green_iron, f, {0, low - 0.25F, deep - 0.1F}, {wide, low + 0.5F, deep});
    box(to, Stuff::canopy_edge, f, {0, low + 0.43F, deep - 0.16F}, {wide, low + 0.55F, deep + 0.06F});
    const int lamps = std::max(1, static_cast<int>(wide / 4.5F));
    for (int i = 0; i < lamps; ++i) {
        const float x = (static_cast<float>(i) + 0.5F) * wide / static_cast<float>(lamps);
        box(to, Stuff::lamp_glass, f, {x - 0.6F, low - 0.05F, deep * 0.5F - 0.07F}, {x + 0.6F, low - 0.005F, deep * 0.5F + 0.07F}, kNoTop);
        bar(to, Stuff::green_iron, f(x - wide / static_cast<float>(lamps) / 2 + 0.2F, low + 2.1F, 0.05F), f(x - wide / static_cast<float>(lamps) / 2 + 0.2F, low + 0.5F, deep - 0.4F), 0.03F, 6);
    }
}

void crown(Solid& to, const Front& f, float wide, bool tower) {
    dentils(to, Stuff::render_plain, f, 0, wide, kHigh - 0.3F, kHigh + 0.1F, 0.42F, 0.55F);
    if (tower) {
        slab(to, Stuff::render_plain, f, 0.1F, wide - 0.1F, kTop - 0.2F, kTop + 0.9F, 0.1F);
        return;
    }
    balustrade(to, Stuff::render_plain, f, 0.3F, wide - 0.3F, kTop - 0.15F, kTop + 0.85F, -0.3F);
}

}  // namespace

void build_long_front(Solid& to, const Land& land) {
    Line path{in_grid(-51.0, 4)};
    Point before = in_grid(-51.0, 1.8);
    for (const Part& part : kParts) {
        const Point from = in_grid(part.from, part.v), into = in_grid(part.into, part.v);
        path.push_back(from), path.push_back(into);
        box(to, Stuff::render, front_along(before, from, kStationLevel), {-0.02F, -4.5F, -0.3F}, {static_cast<float>(length(from - before)) + 0.02F, kHigh, 0}, kNoBack);  // where the front steps in or out
        before = into;
        const Front f = front_along(from, into, kStationLevel);
        const auto wide = static_cast<float>(part.from - part.into);
        if (part.tower) {
            tower(to, f, wide);
        } else {
            constexpr float kBay = 4.15F, kPier = 0.8F;
            const int bays = std::max(1, static_cast<int>(std::lround(wide / kBay)));
            const float step = wide / static_cast<float>(bays);
            for (int i = 0; i < bays; ++i) {
                bay(to, f.moved(static_cast<float>(i) * step, 0, 0), step);
            }
            for (int i = 0; i <= bays; ++i) {
                const float x = std::clamp(static_cast<float>(i) * step - kPier / 2, 0.0F, wide - kPier);
                slab(to, Stuff::render, f, x, x + kPier, kFirst, kHigh - 0.5F, 0.24F);
                slab(to, Stuff::render_plain, f, x - 0.05F, x + kPier + 0.05F, kHigh - 1.3F, kHigh - 0.5F, 0.32F);
            }
        }
        // The street falls by three metres along this front, so shops and veranda step down with it.
        const int steps = std::max(1, static_cast<int>(std::lround(wide / 12)));
        for (int i = 0; i < steps; ++i) {
            const float step = wide / static_cast<float>(steps), x = static_cast<float>(i) * step;
            const Front own = f.moved(x, 0, 0);
            const Point middle = from + unit(into - from) * static_cast<double>(x + step / 2);
            const auto foot = static_cast<float>(land.height(middle - kAlongSwanston) - kStationLevel);
            shops(to, own, step, foot, part.tower ? 1 : std::max(1, static_cast<int>(std::lround(step / 4.15F))), 0.9F, static_cast<std::uint32_t>(-part.from * 10) + static_cast<std::uint32_t>(i));
            veranda(to, own, step, foot, static_cast<float>(part.v) + (part.from > -112 ? 2.0F : 3.0F));
        }
        crown(to, f, wide, part.tower);
    }
    path.push_back(in_grid(-281.8, 2.7)), path.push_back(in_grid(-281.8, 14.0));
    moulding(to, Stuff::render_plain, path, false, kStationLevel + kHigh, sized(kCorniceLine, 0.95F, kTop - kHigh - 0.1F));
    // The short front to Elizabeth Street, and the long one to the railway: brick, with plain rows of windows.
    const double low = 3.6;
    walls(to, Stuff::render, std::array{in_grid(-277.3, 0.55), in_grid(-281.8, 2.7), in_grid(-279, 5)}, low, kStationLevel + kHigh);
    for (const auto& [a, b] : {std::pair{in_grid(-281.8, 2.7), in_grid(-281.8, 14.0)}, {in_grid(-281.8, 14.0), in_grid(-231.4, 13.0)}, {in_grid(-231.4, 12.6), in_grid(-51, 12.6)}}) {
        const Front f = front_along(a, b, kStationLevel);
        const auto wide = static_cast<float>(length(b - a));
        box(to, Stuff::station_brick, f, {0, static_cast<float>(low - kStationLevel), -0.3F}, {wide, kFirst, 0}, kNoBack | kNoBottom | kNoTop);
        for (const auto& [y, next] : {std::pair{kFirst, kSecond}, {kSecond, kThird}, {kThird, kHigh}}) {
            std::vector<Hole> holes;
            const int count = std::max(1, static_cast<int>(wide / 3.7F));
            for (int i = 0; i < count; ++i) {
                const float x = (static_cast<float>(i) + 0.5F) * wide / static_cast<float>(count);
                holes.push_back({x - 0.75F, x + 0.75F, 0.9F, 2.95F, 0.3F});
            }
            const Front own = f.moved(0, y, 0);
            pierced(to, Stuff::station_brick, Stuff::render_plain, own, wide, next - y, holes, 0.25F);
            for (const Hole& hole : holes) {
                sash(to, own, hole, kSash);
            }
            slab(to, Stuff::render_plain, own, 0, wide, -0.12F, 0.18F, 0.12F);
        }
        slab(to, Stuff::render_plain, f, 0, wide, kHigh, kTop, 0.25F);
    }
    // The roof behind the railing, as it was measured: flat at 27 m, with low houses on it.
    const double roof = kStationRoof - 0.35;
    lid(to, Stuff::roof, tidy({in_grid(-51, 1.9), in_grid(-281.5, 1.0), in_grid(-281.5, 13.6), in_grid(-51, 12.4)}), {}, roof);
    for (const auto& [u0, u1, v0, v1, high] : {std::array{-66.2, -74.1, 5.6, 10.8, 30.0}, {-180.6, -188.3, 5.6, 10.4, 29.8}, {-119.9, -133.0, 3.0, 10.4, 29.5}, {-209.6, -222.6, 3.0, 10.0, 28.7}, {-232.5, -244.9, 3.0, 9.8, 30.2}, {-253.1, -272.0, 5.0, 11.4, 28.5}}) {
        const double middle = (v0 + v1) / 2, eaves = roof + (high - roof) * 0.45;
        const std::array plan{in_grid(u0, v0), in_grid(u1, v0), in_grid(u1, v1), in_grid(u0, v1)};
        walls(to, Stuff::render_plain, plan, roof, eaves);
        const auto at = [&](double u, double v, double y) { const Point p = in_grid(u, v); return Vec3{static_cast<float>(p.x), static_cast<float>(y), static_cast<float>(p.z)}; };
        const double inset = (v1 - v0) * 0.45;
        const Vec3 a = at(u0, v0, eaves), b = at(u1, v0, eaves), c = at(u1, v1, eaves), d = at(u0, v1, eaves), e = at(u0 - inset, middle, high), g = at(u1 + inset, middle, high);
        face(to, Stuff::roof_tin, {a, b, g, e}), face(to, Stuff::roof_tin, {c, d, e, g}), face(to, Stuff::roof_tin, {b, c, g}), face(to, Stuff::roof_tin, {d, a, e});
    }
}

}  // namespace street

// St Paul's Cathedral (William Butterfield, 1891; the spires 1926 to 1932). Outlines and heights were measured: aisles to 21 m, the front's towers square to 38 and their spires
// to 62, the great tower square to 62 and its spire to 101. How its walls are divided was read off free photographs.
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "engine/tools/smooth_street/town.hpp"
#include "engine/tools/smooth_street/trim.hpp"

namespace street {

namespace {

constexpr float kTau = 2 * std::numbers::pi_v<float>;
constexpr double kFoot = 8.1;
constexpr float kDown = -1.2F;  // the walls go so far into the ground

// Pointed arches are made of a round one with a steep little gable over it: from the street it is the gable's line that one sees.
void lancet(Solid& to, Stuff stone, const Front& f, const Hole& hole, int lights) {
    sash(to, f, hole, {.frame = Stuff::pale_stone, .glass = Stuff::church_glass, .columns = lights, .rows = 1, .back = 0.45F, .wide = 0.14F, .bar = 0.08F});
    arch_band(to, Stuff::pale_stone, f, hole, std::min(0.45F, (hole.right - hole.left) * 0.25F), 0.14F, 9);
    const float middle = (hole.left + hole.right) / 2, half = (hole.right - hole.left) / 2;
    const float top = hole.high + half * 0.85F, low = hole.high - hole.rise * 0.55F;
    bar(to, stone, f(middle - half * 1.25F, low, 0.12F), f(middle, top, 0.12F), 0.09F, 4), bar(to, stone, f(middle + half * 1.25F, low, 0.12F), f(middle, top, 0.12F), 0.09F, 4);
}

// A wall of stone with bands of a paler one, and windows in it.
void banded(Solid& to, Stuff stone, const Front& f, float wide, float high, std::span<const Hole> holes, int lights) {
    pierced(to, stone, Stuff::pale_stone, f, wide, high, holes, 0.5F);
    for (const Hole& hole : holes) {
        lancet(to, stone, f, hole, lights);
    }
}
void band(Solid& to, const Front& f, float wide, float y, float high = 0.28F, float out = 0.14F) { slab(to, Stuff::pale_stone, f, -out, wide + out, y, y + high, out); }

// Steps back twice on its way up, with sloping tops.
void buttress(Solid& to, Stuff stone, const Front& f, float wide, float high, float out) {
    float y = kDown;
    for (const auto& [to_y, deep] : {std::array{high * 0.35F, out}, {high * 0.72F, out * 0.68F}, {high, out * 0.38F}}) {
        box(to, stone, f, {-wide / 2, y, 0}, {wide / 2, to_y, deep}, kNoBack | kNoBottom);
        face(to, Stuff::pale_stone, {f(-wide / 2, to_y, deep + 0.05F), f(wide / 2, to_y, deep + 0.05F), f(wide / 2, to_y + deep * 0.5F, 0), f(-wide / 2, to_y + deep * 0.5F, 0)});
        face(to, stone, {f(wide / 2, to_y, deep), f(wide / 2, to_y, 0), f(wide / 2, to_y + deep * 0.5F, 0)}), face(to, stone, {f(-wide / 2, to_y, 0), f(-wide / 2, to_y, deep), f(-wide / 2, to_y + deep * 0.5F, 0)});
        y = to_y;
    }
}

void pinnacle(Solid& to, Stuff stone, const Front& f, float half, float shaft, float point) {
    box(to, stone, f, {-half, 0, -half}, {half, shaft, half}, kNoBottom | kNoTop);
    for (int i = 0; i < 4; ++i) {
        const Front side = f.turned_left(kTau * static_cast<float>(i) / 4);
        face(to, stone, {side(-half, shaft, half), side(half, shaft, half), side(0, shaft + half * 1.8F, half)});
    }
    spire(to, stone, f.moved(0, shaft, 0), half * 1.25F, point, 4, 0.5F);
    turned(to, Stuff::pale_stone, f.moved(0, shaft + point - 0.15F, 0), {{0, 0}, {half * 0.32F, 0.15F}, {half * 0.12F, 0.3F}, {half * 0.3F, 0.5F}, {0, 0.75F}}, 6);
}

// The tower from where it leaves the church's walls: two storeys of windows, a parapet with pinnacles, and a spire with eight sides.
void spired(Solid& to, double u, double v, float half, double from, double square, double tip, int lights) {
    const Front f = standing(u, v, from);
    const auto high = static_cast<float>(square - from);
    const float shaft = high * 0.80F;  // what was measured as square ends with the pinnacles
    for (int i = 0; i < 4; ++i) {
        const Front side = f.turned_left(kTau * static_cast<float>(i) / 4).moved(-half, 0, half);
        const float wide = 2 * half, each = wide * 0.15F, gap = wide * 0.055F;
        std::vector<Hole> low, tall;
        const float lower = shaft * 0.42F;
        for (int k = 0; k < lights; ++k) {
            const float x = half + (static_cast<float>(k) - static_cast<float>(lights - 1) / 2) * (each + gap * 2);
            tall.push_back({x - each / 2, x + each / 2, shaft * 0.08F, (shaft - lower) * 0.80F, each / 2});
        }
        low.push_back({half - each * 0.7F, half + each * 0.7F, lower * 0.22F, lower * 0.78F, each * 0.7F});
        banded(to, Stuff::spire_stone, side, wide, lower, low, 2);
        banded(to, Stuff::spire_stone, side.moved(0, lower, 0), wide, shaft - lower, tall, 1);
        for (const float y : {-0.1F, lower - 0.2F, shaft - 0.35F}) {
            band(to, side, wide, y, 0.4F, 0.25F);
        }
        for (const float x : {half * 0.16F, wide - half * 0.16F}) {
            box(to, Stuff::spire_stone, side, {x - half * 0.15F, -0.5F, 0}, {x + half * 0.15F, shaft * 0.93F, half * 0.14F}, kNoBack | kNoBottom);
        }
        for (int k = 0; k < 9; ++k) {  // the parapet's teeth
            const float x = (static_cast<float>(k) + 0.25F) * wide / 9;
            box(to, Stuff::pale_stone, side, {x, shaft, -0.35F}, {x + wide / 18, shaft + half * 0.16F, 0.1F}, kNoBottom);
        }
        pinnacle(to, Stuff::spire_stone, side.moved(half * 0.12F, shaft - 0.2F, -half * 0.12F), half * 0.17F, high * 0.13F, high * 0.20F);
        // A gable with a window at the spire's foot.
        const float g = half * 0.30F, tall_ = half * 1.1F;
        const Front gable = side.moved(half, shaft, -half * 0.22F);
        box(to, Stuff::spire_stone, gable, {-g, 0, -half * 0.5F}, {g, tall_, 0}, kNoBottom | kNoBack);
        pane(to, Stuff::hall_dark, gable.moved(0, 0, 0.02F), {-g * 0.55F, g * 0.55F, tall_ * 0.2F, tall_ * 0.95F, g * 0.55F}, 0);
        face(to, Stuff::pale_stone, {gable(-g * 1.15F, tall_, 0.1F), gable(g * 1.15F, tall_, 0.1F), gable(0, tall_ * 1.75F, 0.1F)});
        face(to, Stuff::spire_stone, {gable(g * 1.15F, tall_, 0.1F), gable(g * 0.6F, tall_, -half * 0.6F), gable(0, tall_ * 1.75F, 0.1F)});
        face(to, Stuff::spire_stone, {gable(-g * 0.6F, tall_, -half * 0.6F), gable(-g * 1.15F, tall_, 0.1F), gable(0, tall_ * 1.75F, 0.1F)});
    }
    const std::array lid_at{in_grid(u - static_cast<double>(half), v - static_cast<double>(half)), in_grid(u - static_cast<double>(half), v + static_cast<double>(half)), in_grid(u + static_cast<double>(half), v + static_cast<double>(half)),
                            in_grid(u + static_cast<double>(half), v - static_cast<double>(half))};
    lid(to, Stuff::slate, lid_at, {}, from + static_cast<double>(shaft));
    const Front foot = f.moved(0, shaft, 0);
    const float rises = static_cast<float>(tip - from) - shaft, wide = half * 0.90F;
    spire(to, Stuff::spire_stone, foot, wide, rises - 1.2F, 8, 0.5F, 0.12F);
    for (const float t : {0.3F, 0.52F, 0.72F}) {
        const float r = std::lerp(wide, 0.12F, t);
        turned(to, Stuff::pale_stone, foot.turned_left(kTau / 16).moved(0, t * (rises - 1.2F), 0), {{r, -0.2F}, {r + 0.10F, -0.1F}, {r + 0.10F, 0.1F}, {r - 0.06F, 0.2F}}, 8, false);
    }
    for (int i = 0; i < 8; ++i) {  // small leaves of stone up each edge
        const float a = (static_cast<float>(i) + 0.5F) / 8 * kTau;
        for (float t = 0.08F; t < 0.94F; t += 1.7F / rises) {
            const float r = std::lerp(wide, 0.12F, t);
            const Front at{foot.at + (foot.right * std::sin(a) + foot.out * std::cos(a)) * r + foot.up * (t * (rises - 1.2F)), foot.right, foot.up, foot.out};
            box(to, Stuff::spire_stone, at, {-0.11F, -0.1F, -0.11F}, {0.11F, 0.16F, 0.11F});
        }
    }
    const Front top = foot.moved(0, rises - 1.3F, 0);
    bar(to, Stuff::gilt, top(0, 0, 0), top(0, 2.4F, 0), 0.06F), bar(to, Stuff::gilt, top(-0.5F, 1.6F, 0), top(0.5F, 1.6F, 0), 0.06F);
}

// One of the two towers of the front as far as the church itself reaches.
void front_tower(Solid& to, double u0, double u1) {
    constexpr double kNorth = -46.6, kSouth = -37.8;
    constexpr float kHigh = 16.5F;
    const std::array<std::array<Point, 2>, 3> sides{{{in_grid(u0, kSouth), in_grid(u1, kSouth)}, {in_grid(u1, kSouth), in_grid(u1, kNorth)}, {in_grid(u0, kNorth), in_grid(u0, kSouth)}}};
    for (const auto& [a, b] : sides) {
        const Front f = front_along(a, b, kFoot);
        const auto wide = static_cast<float>(length(b - a));
        const float middle = wide / 2;
        pierced(to, Stuff::sandstone, Stuff::pale_stone, f.moved(0, kDown, 0), wide, 10.5F - kDown, std::array{Hole{middle - 1.15F, middle + 1.15F, 2.6F - kDown, 8.6F - kDown, 1.15F}}, 0.6F);
        lancet(to, Stuff::sandstone, f, {middle - 1.15F, middle + 1.15F, 2.6F, 8.6F, 1.15F}, 2);
        banded(to, Stuff::sandstone, f.moved(0, 10.5F, 0), wide, kHigh - 10.5F, std::array{Hole{middle - 1.35F, middle - 0.35F, 0.9F, 3.1F, 0.5F}, Hole{middle + 0.35F, middle + 1.35F, 0.9F, 3.1F, 0.5F}}, 1);
        const Front round = f.moved(middle, 15.1F, 0);
        turned(to, Stuff::pale_stone, {round.at, f.right, f.out, f.up * -1}, {{0.85F, 0}, {0.85F, 0.2F}, {0.6F, 0.2F}, {0.55F, 0.06F}}, 20);
        turned(to, Stuff::church_glass, {round.at, f.right, f.out, f.up * -1}, {{0.56F, 0.07F}, {0, 0.07F}}, 20);
        for (const float y : {1.6F, 2.1F, 9.9F, 10.35F, 14.0F, kHigh - 0.3F}) {
            band(to, f, wide, y);
        }
        for (const float x : {0.55F, wide - 0.55F}) {
            buttress(to, Stuff::sandstone, f.moved(x, 0, 0), 1.1F, kHigh - 1.2F, 1.15F);
        }
    }
    const double half = (u1 - u0) / 2;
    spired(to, (u0 + u1) / 2, (kNorth + kSouth) / 2, static_cast<float>(half) * 0.98F, kFoot + static_cast<double>(kHigh), 41.5, 61.7, 3);
}

// Gable and great window between the towers, and the portal with its own small gable.
void middle_front(Solid& to) {
    constexpr double kWest = 38.6, kEast = 48.7, kSouth = -38.2;
    const Front f = front_along(in_grid(kWest, kSouth), in_grid(kEast, kSouth), kFoot);
    const auto wide = static_cast<float>(kEast - kWest);
    const float middle = wide / 2;
    constexpr float kHigh = 17.5F, kGable = 23.6F;
    const std::array<Hole, 4> holes{{{middle - 1.5F, middle + 1.5F, kDown, 4.9F, 1.5F}, {middle - 2.5F, middle + 2.5F, 7.4F, 16.0F, 2.5F}, {middle - 4.3F, middle - 3.3F, 8.4F, 12.0F, 0.5F}, {middle + 3.3F, middle + 4.3F, 8.4F, 12.0F, 0.5F}}};
    std::array<Hole, 4> shifted = holes;
    for (Hole& hole : shifted) {
        hole.low -= kDown, hole.high -= kDown;
    }
    pierced(to, Stuff::sandstone, Stuff::pale_stone, f.moved(0, kDown, 0), wide, kHigh - kDown, shifted, 0.8F);
    lancet(to, Stuff::sandstone, f, holes[1], 5), lancet(to, Stuff::sandstone, f, holes[2], 1), lancet(to, Stuff::sandstone, f, holes[3], 1);
    face(to, Stuff::sandstone, {f(0, kHigh, 0), f(wide, kHigh, 0), f(middle, kGable, 0)});
    face(to, Stuff::sandstone, {f(wide, kHigh, -0.6F), f(0, kHigh, -0.6F), f(middle, kGable, -0.6F)});
    bar(to, Stuff::pale_stone, f(0, kHigh, -0.2F), f(middle, kGable, -0.2F), 0.38F, 4), bar(to, Stuff::pale_stone, f(wide, kHigh, -0.2F), f(middle, kGable, -0.2F), 0.38F, 4);
    // A row of niches under the gable, and the tracery's rose over the window's lights.
    for (int i = 0; i < 7; ++i) {
        const float x = middle + (static_cast<float>(i) - 3) * 1.1F;
        pane(to, Stuff::hall_dark, f.moved(0, 0, 0.03F), {x - 0.32F, x + 0.32F, 16.9F, 18.3F - 0.15F * std::abs(static_cast<float>(i) - 3), 0.32F}, 0);
        turned(to, Stuff::pale_stone, f.moved(x + 0.55F, 16.8F, 0.1F), {{0.1F, 0}, {0.07F, 0.15F}, {0.07F, 1.1F}, {0.14F, 1.3F}}, 8);
    }
    for (const float y : {2.0F, 6.9F, 16.45F}) {
        for (const auto& [a, b] : {std::pair{0.0F, y < 4 ? middle - 1.8F : wide}, {y < 4 ? middle + 1.8F : wide, wide}}) {
            if (b > a) {
                slab(to, Stuff::pale_stone, f, a, b, y, y + 0.3F, 0.16F);
            }
        }
    }
    const Front rose = f.moved(middle, 13.75F, -0.4F);
    turned(to, Stuff::pale_stone, {rose.at, f.right, f.out, f.up * -1}, {{1.35F, 0}, {1.35F, 0.2F}, {1.12F, 0.2F}, {1.12F, 0}}, 24);
    for (int i = 0; i < 6; ++i) {
        const float a = kTau * static_cast<float>(i) / 6;
        bar(to, Stuff::pale_stone, rose(0, 0, 0.1F), rose(std::sin(a) * 1.2F, std::cos(a) * 1.2F, 0.1F), 0.07F, 6);
    }
    // The portal stands out, with a steep gable; its door lies deep.
    const Front door = f.moved(middle, 0, 1.3F);
    const Hole way{-1.5F + 2.4F, 1.5F + 2.4F, 0.9F - kDown, 4.9F - kDown, 1.5F};
    pierced(to, Stuff::sandstone, Stuff::pale_stone, door.moved(-2.4F, kDown, 0), 4.8F, 5.3F - kDown, {&way, 1}, 2.0F);
    for (const float side : {-1.0F, 1.0F}) {
        box(to, Stuff::sandstone, door, {side < 0 ? -2.4F : 2.3F, kDown, -1.3F}, {side < 0 ? -2.3F : 2.4F, 5.3F, 0}, kNoBottom | kNoBack);
        pinnacle(to, Stuff::sandstone, door.moved(side * 2.4F, 5.2F, -0.3F), 0.32F, 1.6F, 2.0F);
    }
    face(to, Stuff::sandstone, {door(-2.4F, 5.3F, 0), door(2.4F, 5.3F, 0), door(0, 9.3F, 0)});
    face(to, Stuff::slate, {door(2.5F, 5.2F, 0.1F), door(2.5F, 5.2F, -1.3F), door(0, 9.4F, -1.3F), door(0, 9.4F, 0.1F)}), face(to, Stuff::slate, {door(-2.5F, 5.2F, -1.3F), door(-2.5F, 5.2F, 0.1F), door(0, 9.4F, 0.1F), door(0, 9.4F, -1.3F)});
    for (const float side : {-1.0F, 1.0F}) {
        bar(to, Stuff::pale_stone, door(side * 2.5F, 5.2F, 0), door(0, 9.45F, 0), 0.2F, 4);
    }
    for (const float deep : {0.05F, -0.45F, -0.95F}) {
        arch_band(to, Stuff::pale_stone, door.moved(0, 0, deep), {-1.5F - deep * 0.1F, 1.5F + deep * 0.1F, 0.9F, 4.9F, 1.5F}, 0.38F, 0.12F, 11);
    }
    box(to, Stuff::shop_dark, door, {-1.5F, 0.9F, -2.1F}, {1.5F, 4.8F, -2.0F}, kNoBack);
    for (const float x : {-0.75F, 0.75F}) {
        box(to, Stuff::bark, door, {x - 0.7F, 0.9F, -2.0F}, {x + 0.7F, 3.4F, -1.9F}, kNoBack);
    }
    for (int i = 0; i < 6; ++i) {  // steps over the whole front
        const float out = 4.6F - 0.42F * static_cast<float>(i), y = 0.15F * static_cast<float>(i + 1);
        box(to, Stuff::base_stone, f, {-3, y - 0.15F - (i == 0 ? 1.0F : 0.0F), 0}, {wide + 3, y, out}, kNoBack | kNoBottom);
    }
}

// The long walls: an aisle with a lean-to roof, and above it the nave's own windows.
void nave(Solid& to) {
    constexpr double kNorth = -89.3, kSouth = -46.6, kAisle = 16.2, kLean = 20.2, kEaves = 25.0, kRidge = 31.2;
    constexpr int kBays = 7;
    struct Flank {
        double outer, inner;
    };
    for (const Flank& flank : {Flank{32.7, 37.6}, Flank{54.6, 49.9}}) {
        const bool west = flank.outer < flank.inner;
        const Point a = in_grid(flank.outer, west ? kNorth : kSouth), b = in_grid(flank.outer, west ? kSouth : kNorth);
        const Point c = in_grid(flank.inner, west ? kNorth : kSouth), d = in_grid(flank.inner, west ? kSouth : kNorth);
        const Front low = front_along(a, b, kFoot), high = front_along(c, d, kLean);
        const auto wide = static_cast<float>(kSouth - kNorth), step = wide / kBays;
        std::vector<Hole> below, above;
        for (int i = 0; i < kBays; ++i) {
            const float x = (static_cast<float>(i) + 0.5F) * step;
            below.push_back({x - 1.25F, x + 1.25F, 2.4F, 6.9F, 1.25F});
            for (const float side : {-1.05F, 1.05F}) {
                above.push_back({x + side - 0.6F, x + side + 0.6F, 0.7F, 3.9F, 0.6F});
            }
            buttress(to, Stuff::sandstone, low.moved(static_cast<float>(i) * step, 0, 0), 0.9F, static_cast<float>(kAisle - kFoot), 1.5F);
        }
        slab(to, Stuff::sandstone, low, 0, wide, kDown, 0, 0.1F);
        banded(to, Stuff::sandstone, low, wide, static_cast<float>(kAisle - kFoot), below, 2);
        banded(to, Stuff::sandstone, high, wide, static_cast<float>(kEaves - kLean), above, 1);
        for (const float y : {1.4F, 1.9F, 7.5F}) {
            band(to, low, wide, y);
        }
        band(to, high, wide, static_cast<float>(kEaves - kLean) - 0.3F, 0.35F, 0.3F);
        const Point out = right_of(unit(b - a)) * 0.35;
        const auto at = [&](Point p, double y) { return Vec3{static_cast<float>(p.x), static_cast<float>(y), static_cast<float>(p.z)}; };
        face(to, Stuff::slate, {at(a + out, kAisle - 0.1), at(b + out, kAisle - 0.1), at(d, kLean + 0.1), at(c, kLean + 0.1)});
        const Point e = in_grid(43.75, west ? kNorth - 6 : kSouth + 8), g = in_grid(43.75, west ? kSouth + 8 : kNorth - 6);
        const Point c1 = in_grid(flank.inner, west ? kNorth - 6 : kSouth + 8), d1 = in_grid(flank.inner, west ? kSouth + 8 : kNorth - 6);
        face(to, Stuff::slate, {at(c1 + out, kEaves - 0.1), at(d1 + out, kEaves - 0.1), at(g, kRidge), at(e, kRidge)});
    }
}

// The arms of the cross and the choir behind the great tower: plain walls with one great window each, and steep roofs.
void arm(Solid& to, double u0, double v0, double u1, double v1, double eaves, double ridge, bool along_u) {
    const std::array plan{in_grid(u0, v0), in_grid(u0, v1), in_grid(u1, v1), in_grid(u1, v0)};
    for (std::size_t i = 0; i < 4; ++i) {
        const Point a = plan[i], b = plan[(i + 1) % 4];
        const Front f = front_along(a, b, kFoot);
        const auto wide = static_cast<float>(length(b - a)), high = static_cast<float>(eaves - kFoot);
        const bool gable = along_u == (i == 0 || i == 2);
        const float half = std::min(wide * 0.24F, 2.4F);
        box(to, Stuff::sandstone, f, {0, kDown, -0.5F}, {wide, 0, 0.1F}, kNoBack | kNoBottom);
        banded(to, Stuff::sandstone, f, wide, high, std::array{Hole{wide / 2 - half, wide / 2 + half, high * 0.35F, high * 0.92F, half}}, gable ? 4 : 2);
        for (const float y : {1.4F, 1.9F, high * 0.28F, high - 0.3F}) {
            band(to, f, wide, y);
        }
        if (gable) {
            face(to, Stuff::sandstone, {f(0, high, 0), f(wide, high, 0), f(wide / 2, static_cast<float>(ridge - kFoot), 0)});
            bar(to, Stuff::pale_stone, f(0, high, -0.1F), f(wide / 2, static_cast<float>(ridge - kFoot), -0.1F), 0.28F, 4), bar(to, Stuff::pale_stone, f(wide, high, -0.1F), f(wide / 2, static_cast<float>(ridge - kFoot), -0.1F), 0.28F, 4);
        }
        for (const float x : {0.5F, wide - 0.5F}) {
            buttress(to, Stuff::sandstone, f.moved(x, 0, 0), 1.0F, high - 1, 1.0F);
        }
    }
    const double m = along_u ? (v0 + v1) / 2 : (u0 + u1) / 2, e = eaves - 0.05;
    if (along_u) {
        face(to, Stuff::slate, {spot(u1, v0, e), spot(u0, v0, e), spot(u0, m, ridge), spot(u1, m, ridge)}), face(to, Stuff::slate, {spot(u0, v1, e), spot(u1, v1, e), spot(u1, m, ridge), spot(u0, m, ridge)});
    } else {
        face(to, Stuff::slate, {spot(u0, v0, e), spot(u0, v1, e), spot(m, v1, ridge), spot(m, v0, ridge)}), face(to, Stuff::slate, {spot(u1, v1, e), spot(u1, v0, e), spot(m, v0, ridge), spot(m, v1, ridge)});
    }
}

}  // namespace

void build_cathedral(Town& to) {
    Built church{.name = "cathedral", .solid = {}};
    Solid& s = church.solid;
    front_tower(s, 30.2, 38.6), front_tower(s, 48.7, 57.0);
    middle_front(s);
    nave(s);
    arm(s, 29.5, -102.7, 60.7, -89.6, 21.2, 29.0, true);
    arm(s, 37.6, -119.2, 50.2, -102, 21.2, 29.0, false);
    spired(s, 43.8, -96.2, 6.8F, 24.0, 65.5, 101.3, 3);
    to.built.push_back(std::move(church));
}

}  // namespace street

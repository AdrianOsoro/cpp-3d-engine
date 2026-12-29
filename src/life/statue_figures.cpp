#include "life/statue_figures.hpp"

#include <array>
#include <cmath>

#include "life/carver.hpp"

using carving::Carver;
using carving::Dress;
using carving::Joints;
using carving::Metal;
using carving::V3;

namespace {

constexpr std::array kFigures{
    StatueFigure{"Burke and Wills Monument", 3, "statue: Burke and Wills", 2},
    StatueFigure{"Captain Matthew Flinders", 2, "statue: Matthew Flinders", 4},
};

constexpr Metal kDarkBronze{"black_terracotta", "gray_terracotta", "brown_terracotta"};
constexpr Metal kBrownBronze{"gray_terracotta", "brown_terracotta", "exposed_copper"};
using Parts = std::vector<ModelPart>;

// Burke stands, bearded, with his forearm on the shoulder of Wills, who sits on a rock with an open book in his lap.
// (Charles Summers, 1865.) The group is about twice as large as life.
Parts burke() {
    Parts parts;
    const Carver c(parts, {-0.6, 0.06, -0.1}, 1.72, 6);
    Joints j;
    j.shoulder[0] = {0.20, 1.46, 0.01};
    j.elbow[0] = {0.40, 1.23, 0.05};
    j.hand[0] = {0.55, 1.10, -0.02};
    j.elbow[1] = {-0.29, 1.17, -0.06};
    j.hand[1] = {-0.24, 0.97, 0.13};
    j.knee[0] = {0.13, 0.51, 0.10};
    j.ankle[0] = {0.15, 0.09, 0.12};
    j.ankle[1] = {-0.13, 0.09, -0.06};
    j.looks = -8;
    person(c, j, {.beard = true, .coat = 0.62, .boots = true}, kDarkBronze);
    c.box(kDarkBronze.dark, {0.05, -0.02, 0.05}, {0.62, 0.04, 0.62});  // the ground they are cast on
    return parts;
}
Parts wills() {
    Parts parts;
    const Carver c(parts, {0.76, 0.06, 0.05}, 1.72, -4);
    Joints j;
    j.hip = {0, 0.52, -0.20};
    j.waist = {0, 0.68, -0.20};
    j.neck = {0, 1.06, -0.12};
    j.head = {0, 1.21, -0.04};
    j.shoulder = {{{0.20, 1.00, -0.12}, {-0.20, 1.00, -0.12}}};
    j.elbow = {{{0.27, 0.73, -0.06}, {-0.28, 0.73, -0.06}}};
    j.hand = {{{0.15, 0.68, 0.14}, {-0.09, 0.70, 0.17}}};
    j.knee = {{{0.14, 0.53, 0.24}, {-0.13, 0.50, 0.26}}};
    j.ankle = {{{0.15, 0.09, 0.20}, {-0.15, 0.09, 0.34}}};
    j.looks = -4;
    person(c, j, {.boots = true}, kDarkBronze);
    // The rock he sits on, and the book.
    c.box(kDarkBronze.dark, {0, 0.21, -0.24}, {0.46, 0.42, 0.36}, 12);
    c.box(kDarkBronze.dark, {0.04, 0.16, -0.20}, {0.40, 0.33, 0.48}, -21);
    c.box(kDarkBronze.plain, {-0.06, 0.38, -0.26}, {0.34, 0.09, 0.30}, 33);
    c.box(kDarkBronze.dark, {0, -0.02, 0.05}, {0.62, 0.04, 0.80});
    for (const double side : {-1.0, 1.0}) {
        c.limb(kDarkBronze.light, {side * 0.005 + 0.02, 0.655, 0.19}, {side * 0.14 + 0.02, 0.675, 0.19}, 0.025, 0.20);
    }
    c.limb(kDarkBronze.light, {-0.08, 0.68, 0.25}, {-0.12, 0.80, 0.21}, 0.012, 0.012);  // the pencil
    return parts;
}

// Flinders stands in the bow of a boat that two seamen bring ashore. (Web Gilbert, 1925.)
constexpr double kBoatFloor = 0.34;
Parts flinders() {
    Parts parts;
    const Carver c(parts, {0, kBoatFloor, 0.75}, 1.38);
    Joints j;
    j.elbow = {{{0.30, 1.17, 0.02}, {-0.30, 1.17, 0.02}}};
    j.hand = {{{-0.02, 1.20, 0.20}, {0.02, 1.26, 0.17}}};
    j.knee[0] = {0.12, 0.52, 0.12};
    j.ankle[0] = {0.13, 0.13, 0.16};
    j.ankle[1] = {-0.13, 0.09, -0.08};
    j.looks = 10;
    person(c, j, {.coat = 0.55, .epaulettes = true, .boots = true}, kBrownBronze);
    return parts;
}
Parts boat() {
    Parts parts;
    const Carver c(parts, {0, 0, 0}, 1);
    const Metal& m = kBrownBronze;
    struct Rib {
        double z, half, low, high;  // half its width at the top, its bottom and its top
    };
    constexpr std::array<Rib, 5> ribs{{{-2.1, 0.42, 0.16, 0.80}, {-1.0, 0.66, 0.08, 0.74}, {0.2, 0.68, 0.08, 0.80}, {1.4, 0.44, 0.16, 0.98}, {2.35, 0.03, 0.45, 1.30}}};
    constexpr double kNarrow = 0.45, kSwell = 0.86;  // of the width at the top: at the keel, and half way up
    for (std::size_t i = 0; i + 1 < ribs.size(); ++i) {
        const Rib &a = ribs[i], &b = ribs[i + 1];
        for (const double side : {-1.0, 1.0}) {
            const auto plank = [&](std::string_view block, double lower, double upper, double in, double out) {
                const auto at = [&](const Rib& r) { return V3{side * r.half * (in + out) / 2, r.low + (r.high - r.low) * (lower + upper) / 2, r.z}; };
                const double rise = ((a.high - a.low) + (b.high - b.low)) / 2 * (upper - lower), lean = (a.half + b.half) / 2 * (out - in);
                // The wide side of the plank leans outward.
                const V3 outward{side * rise, -lean, 0};
                const V3 from = at(a), to = at(b), step = (to - from) * 0.02;
                c.limb(block, from - step, to + step, std::hypot(rise, lean) * 1.12, 0.05, outward);
            };
            plank(m.plain, 0, 0.5, kNarrow, kSwell);
            plank(m.dark, 0.5, 0.95, kSwell, 1);
            const V3 from{side * a.half, a.high, a.z}, to{side * b.half, b.high, b.z};
            c.limb(m.light, from, to, 0.09, 0.05, {0, 1, 0});  // the rail along the top
        }
        c.limb(m.dark, {0, a.low - 0.02, a.z}, {0, b.low - 0.02, b.z}, 0.10, 0.12, {0, 1, 0});  // the keel
    }
    c.limb(m.dark, {0, 0.36, 2.28}, {0, 1.42, 2.46}, 0.09, 0.13);  // the stem
    c.box(m.plain, {0, 0.48, -2.1}, {0.74, 0.60, 0.05});           // the stern
    c.box(m.plain, {0, 0.22, -0.4}, {0.80, 0.05, 3.2});            // the floor
    c.box(m.plain, {0, 0.30, 0.95}, {0.62, 0.08, 1.1});            // and where he stands
    for (const double z : {-1.4, -0.5}) {
        c.box(m.light, {0, 0.60, z}, {1.14, 0.05, 0.24});
    }
    return parts;
}
// They lean into it with both hands on the rail, one leg stretched behind them.
Parts seaman(double side) {
    Parts parts;
    const Carver c(parts, {side * 1.13, 0, side * 0.25 - 0.55}, 1.3, side * -12);
    Joints j;
    j.hip = {0, 0.88, -0.22};
    j.waist = {0, 1.02, -0.14};
    j.neck = {0, 1.35, 0.13};
    j.head = {0, 1.49, 0.24};
    j.shoulder = {{{0.20, 1.28, 0.12}, {-0.20, 1.28, 0.12}}};
    // The hands lie on the boat's rail, which is on their inner side.
    j.elbow = {{{0.24 - side * 0.05, 1.0, 0.26}, {-0.24 - side * 0.05, 1.0, 0.26}}};
    j.hand = {{{0.12 - side * 0.24, 0.72, 0.46}, {-0.12 - side * 0.24, 0.72, 0.46}}};
    const std::size_t fore = side > 0 ? 0 : 1, back = 1 - fore;
    j.knee[fore] = {side * 0.13, 0.52, 0.12};
    j.ankle[fore] = {side * 0.14, 0.09, 0.0};
    j.knee[back] = {side * -0.09, 0.48, -0.42};
    j.ankle[back] = {side * -0.09, 0.09, -0.68};
    j.looks = side * -10;
    person(c, j, {.rolled_sleeves = true}, kBrownBronze);
    return parts;
}

}  // namespace

std::span<const StatueFigure> statue_figures() { return kFigures; }

std::vector<Model> statue_models() {
    return {
        {"statue: Burke and Wills 1", burke()},    {"statue: Burke and Wills 2", wills()},
        {"statue: Matthew Flinders 1", flinders()}, {"statue: Matthew Flinders 2", boat()}, {"statue: Matthew Flinders 3", seaman(-1)}, {"statue: Matthew Flinders 4", seaman(1)},
    };
}

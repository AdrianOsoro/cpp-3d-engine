#include <array>
#include <cmath>
#include <numbers>

#include "engine/tools/smooth_street/station.hpp"

namespace street {

namespace {

constexpr float kTau = 2 * std::numbers::pi_v<float>;

// A dome of sheet copper with ribs. `squeeze`: how much higher than half a ball it is.
void copper_dome(Solid& to, const Front& f, float radius, float high, int ribs, float rib) {
    constexpr int kSteps = 12;
    const auto at = [&](int i) {
        const float a = static_cast<float>(i) / kSteps * kTau / 4 * 0.94F;
        return std::array{radius * std::cos(a), high * std::sin(a)};
    };
    Profile profile;
    for (int i = 0; i <= kSteps; ++i) {
        profile.push_back(at(i));
    }
    turned(to, Stuff::copper, f, profile, 48);
    for (int k = 0; k < ribs; ++k) {
        const float a = kTau * static_cast<float>(k) / static_cast<float>(ribs), s = std::sin(a), c = std::cos(a);
        std::vector<Vec3> path;
        for (int i = 0; i <= kSteps; ++i) {
            path.push_back(f(profile[static_cast<std::size_t>(i)][0] * s, profile[static_cast<std::size_t>(i)][1], profile[static_cast<std::size_t>(i)][0] * c));
        }
        bars(to, Stuff::copper_dark, path, rib, 6);
    }
}

void flag(Solid& to, const Front& f, float high) {
    turned(to, Stuff::white_paint, f, {{0.09F, 0}, {0.05F, high}, {0, high + 0.02F}}, 8);
    constexpr int kFolds = 8;
    const auto at = [&](int i, float y) { return f(0.06F + static_cast<float>(i) * 0.24F, high - 0.15F - y - 0.02F * static_cast<float>(i * i) * 0.5F, 0.10F * std::sin(static_cast<float>(i) * 1.3F)); };
    for (int i = 0; i < kFolds; ++i) {
        face(to, Stuff::sign_blue, {at(i, 1.0F), at(i + 1, 1.0F), at(i + 1, 0), at(i, 0)}), face(to, Stuff::sign_blue, {at(i, 0), at(i + 1, 0), at(i + 1, 1.0F), at(i, 1.0F)});
    }
}

void great_dome(Solid& to) {
    const Front f = standing(-35.5, 15.9, kStationRoof - 0.3);
    constexpr float kRadius = 7.9F, kDrum = 3.5F, kDome = 7.4F;
    // The drum: eight sides, panels of render, and a cornice that carries the dome.
    const Front turned_by = f.turned_left(kTau / 16);
    turned(to, Stuff::render_plain, turned_by, {{kRadius + 0.55F, 0}, {kRadius + 0.55F, 0.6F}, {kRadius + 0.2F, 0.75F}, {kRadius + 0.2F, kDrum - 0.7F}, {kRadius + 0.45F, kDrum - 0.6F}, {kRadius + 0.55F, kDrum - 0.3F}, {kRadius + 0.95F, kDrum - 0.2F}, {kRadius + 0.95F, kDrum}, {kRadius - 0.5F, kDrum + 0.1F}}, 8, false);
    const Front dome = f.moved(0, kDrum, 0);
    turned(to, Stuff::copper_dark, dome, {{kRadius + 0.35F, 0}, {kRadius + 0.35F, 0.25F}, {kRadius, 0.35F}}, 48);
    copper_dome(to, dome.moved(0, 0.3F, 0), kRadius, kDome, 24, 0.10F);
    for (int i = 0; i < 4; ++i) {  // round windows with hoods, towards the four corners of the crossing
        const Front out = dome.turned_left(kTau * (static_cast<float>(i) + 0.5F) / 4);
        const Front at{out(0, 2.5F, kRadius * 0.86F), out.right, out.out, out.up * -1};
        turned(to, Stuff::copper_dark, at, {{1.05F, -1.6F}, {1.05F, 1.0F}, {1.18F, 1.0F}, {1.18F, 1.25F}, {0.72F, 1.25F}, {0.68F, 1.0F}}, 24);
        turned(to, Stuff::station_glass, at, {{0.7F, 1.02F}, {0, 1.02F}}, 24);
        box(to, Stuff::copper_dark, {out(0, 0, kRadius * 0.86F), out.right, out.up, out.out}, {-1.15F, 0.3F, -0.6F}, {1.15F, 1.9F, 1.05F}, kNoBottom);
    }
    // The lantern: a ring, small columns, a cap, a ball, and the flagpole.
    const Front lantern = dome.moved(0, 0.3F + kDome * 0.985F, 0);
    turned(to, Stuff::copper_dark, lantern, {{1.5F, -0.35F}, {1.5F, 0.1F}, {1.15F, 0.2F}, {0.75F, 0.25F}, {0.75F, 1.5F}}, 20);
    for (int i = 0; i < 8; ++i) {
        const Front out = lantern.turned_left(kTau * static_cast<float>(i) / 8);
        turned(to, Stuff::copper, out.moved(0, 0.2F, 1.0F), {{0.10F, 0}, {0.08F, 1.25F}}, 6);
    }
    turned(to, Stuff::copper_dark, lantern, {{1.25F, 1.45F}, {1.3F, 1.65F}, {0.95F, 1.9F}, {0.55F, 2.5F}, {0.3F, 2.75F}, {0.22F, 3.2F}, {0.36F, 3.45F}, {0.22F, 3.7F}, {0.08F, 4.1F}}, 20);
    flag(to, lantern.moved(0, 4.0F, 0), 4.6F);
}

// The small ones: on a low drum with a railing round it.
void small_dome(Solid& to, double u, double v, float radius, float high, bool on_tower) {
    const Front f = standing(u, v, kStationRoof - 0.2);
    const float drum = high * 0.22F, dome = high * 0.44F;
    turned(to, Stuff::render_plain, f.turned_left(kTau / 16), {{radius + 0.35F, 0}, {radius + 0.35F, drum * 0.25F}, {radius + 0.1F, drum * 0.35F}, {radius + 0.1F, drum * 0.8F}, {radius + 0.4F, drum * 0.9F}, {radius + 0.4F, drum}, {radius * 0.7F, drum + 0.05F}}, 8, false);
    copper_dome(to, f.moved(0, drum, 0), radius, dome, 12, 0.06F);
    for (int i = 0; i < 4; ++i) {
        const Front out = f.turned_left(kTau * static_cast<float>(i) / 4);
        const Front at{out(0, drum + dome * 0.38F, radius * 0.84F), out.right, out.out, out.up * -1};
        turned(to, Stuff::copper_dark, at, {{radius * 0.2F, -0.5F}, {radius * 0.2F, 0.45F}, {radius * 0.13F, 0.45F}, {0, 0.3F}}, 12);
    }
    const float top = drum + dome * 0.97F;
    turned(to, Stuff::copper_dark, f, {{radius * 0.24F, top - 0.1F}, {radius * 0.24F, top + high * 0.03F}, {radius * 0.13F, top + high * 0.05F}, {radius * 0.13F, top + high * 0.15F}, {radius * 0.22F, top + high * 0.17F}, {radius * 0.10F, top + high * 0.24F}, {radius * 0.03F, top + high * 0.34F}, {0, top + high * 0.36F}}, 12);
    if (on_tower) {
        for (const float x : {-1.0F, 1.0F}) {
            for (const float z : {-1.0F, 1.0F}) {
                const Front at = f.moved(x * radius * 1.15F, 0, z * radius * 1.15F);
                box(to, Stuff::render_plain, at, {-0.45F, 0, -0.45F}, {0.45F, 1.5F, 0.45F}, kNoBottom);
                turned(to, Stuff::render_plain, at.moved(0, 1.5F, 0), {{0.5F, 0}, {0.45F, 0.4F}, {0.3F, 0.7F}, {0, 0.85F}}, 12);
            }
        }
    }
}

// At the Elizabeth Street end. The measured height of this part, 34.4 m, is that of its foot only: every photograph shows the tower well above the small domes. Its height is by eye.
void clock_tower(Solid& to) {
    const Front f = standing(-277.6, 4.6, kStationRoof - 0.5);
    constexpr float kHalf = 2.7F, kShaft = 8.6F, kDials = 6.4F;
    for (int i = 0; i < 4; ++i) {
        const Front side = f.turned_left(kTau * static_cast<float>(i) / 4).moved(-kHalf, 0, kHalf);
        const std::array<Hole, 2> slits{{{1.5F, 2.25F, 1.4F, 4.1F, 0.37F}, {3.15F, 3.9F, 1.4F, 4.1F, 0.37F}}};
        pierced(to, Stuff::station_brick, Stuff::render_plain, side, 2 * kHalf, kShaft, slits, 0.3F);
        for (const Hole& slit : slits) {
            pane(to, Stuff::station_glass, side, slit, 0.25F);
            arch_band(to, Stuff::render_plain, side, slit, 0.2F, 0.1F);
        }
        for (const float x : {-0.1F, 2 * kHalf - 0.9F}) {
            slab(to, Stuff::render, side, x, x + 1.0F, 0, kShaft, 0.18F);
        }
        slab(to, Stuff::render_plain, side, -0.2F, 2 * kHalf + 0.2F, 4.6F, 5.0F, 0.3F);
        slab(to, Stuff::render_plain, side, 0.9F, 2 * kHalf - 0.9F, 5.0F, 8.0F, 0.1F);
        clock(to, side.moved(kHalf, kDials, 0.12F), 1.15F, 14.58, Stuff::render_plain);
        // Above the clock a round gable, and at each corner a small turret.
        const Front gable = side.moved(kHalf, kShaft + 0.5F, 0);
        arch_band(to, Stuff::render_plain, gable, {-1.3F, 1.3F, -0.2F, 1.1F, 1.3F}, 0.35F, 0.25F);
        slab(to, Stuff::render_plain, gable, -1.2F, 1.2F, 0, 0.9F, 0.05F);
        const Front corner = side.moved(0, kShaft + 0.6F, 0);
        box(to, Stuff::render_plain, corner, {-0.15F, 0, -0.75F}, {0.75F, 1.3F, 0.15F}, kNoBottom);
        turned(to, Stuff::copper, corner.moved(0.3F, 1.3F, -0.3F), {{0.55F, 0}, {0.5F, 0.35F}, {0.25F, 0.7F}, {0.06F, 0.9F}, {0, 1.5F}}, 12);
    }
    std::array<Point, 4> square;
    for (std::size_t i = 0; i < 4; ++i) {
        const Front side = f.turned_left(kTau * static_cast<float>(i) / 4);
        const Vec3 at = side(-kHalf, 0, kHalf);
        square[i] = {static_cast<double>(at.x), static_cast<double>(at.z)};
    }
    const double level = static_cast<double>(f.at.y) + static_cast<double>(kShaft);
    moulding(to, Stuff::render_plain, square, true, level - 0.4, sized(kCorniceLine, 0.75F, 1.0F));
    lid(to, Stuff::render_plain, square, {}, level + 0.55);
    // The belfry: eight sides with openings, and a small dome.
    const Front belfry = f.moved(0, kShaft + 0.5F, 0);
    for (int i = 0; i < 8; ++i) {
        const float half = 1.85F * std::tan(kTau / 16);
        const Front side = belfry.turned_left(kTau * static_cast<float>(i) / 8).moved(-half, 0, 1.85F);
        const std::array<Hole, 1> arch{{{0.32F, 2 * half - 0.32F, 0.8F, 2.9F, half - 0.32F}}};
        pierced(to, Stuff::render_plain, Stuff::render_plain, side, 2 * half, 3.6F, arch, 0.35F);
        pane(to, Stuff::hall_dark, side, arch[0], 0.34F);
    }
    turned(to, Stuff::render_plain, belfry.turned_left(kTau / 16), {{2.0F, 3.4F}, {2.35F, 3.6F}, {2.4F, 3.9F}, {1.7F, 4.0F}}, 8, false);
    copper_dome(to, belfry.moved(0, 3.95F, 0), 1.8F, 1.9F, 8, 0.05F);
    turned(to, Stuff::copper_dark, belfry.moved(0, 5.8F, 0), {{0.45F, 0}, {0.3F, 0.3F}, {0.3F, 0.8F}, {0.42F, 0.9F}, {0.12F, 1.4F}, {0.04F, 2.9F}, {0, 2.95F}}, 10);
}

}  // namespace

void build_domes(Solid& to) {
    great_dome(to);
    // Each where a part of the roof was measured that rises to 33 or 34 metres.
    small_dome(to, -25.8, 27.4, 2.9F, 7.0F, false);
    small_dome(to, -46.6, 6.7, 3.4F, 6.8F, false);
    for (const auto& [u, v] : {std::array{-115.8, 6.2}, {-137.1, 6.2}, {-206.0, 5.9}, {-227.5, 5.5}, {-249.0, 5.6}}) {
        small_dome(to, u, v, 2.5F, 7.0F, true);
    }
    clock_tower(to);
}

}  // namespace street

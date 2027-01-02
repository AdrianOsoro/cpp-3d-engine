// What fills the last gaps: bicycles at the rails the city has counted, and pigeons between people's feet. Both invented by rule.
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "engine/tools/smooth_street/land.hpp"
#include "engine/tools/smooth_street/sight.hpp"
#include "engine/tools/smooth_street/town.hpp"

namespace street {

namespace {

constexpr float kTau = 2 * std::numbers::pi_v<float>;

Solid bicycle(Stuff paint) {  // along x, its front to the right
    Solid out;
    const Front f{};
    constexpr float kRadius = 0.335F, kApart = 0.52F;
    for (const float x : {-kApart, kApart}) {
        std::vector<Vec3> tyre;
        for (int i = 0; i <= 20; ++i) {
            const float a = kTau * static_cast<float>(i) / 20;
            tyre.push_back({x + kRadius * std::cos(a), kRadius + 0.015F + kRadius * std::sin(a), 0});
        }
        bars(out, Stuff::black, tyre, 0.016F, 5);
        for (int i = 0; i < 9; ++i) {
            const float a = kTau * static_cast<float>(i) / 18;
            const Vec3 spoke{kRadius * std::cos(a), kRadius * std::sin(a), 0}, hub{x, kRadius + 0.015F, 0};
            bar(out, Stuff::steel, hub - spoke, hub + spoke, 0.0025F, 3);
        }
    }
    const Vec3 back{-kApart, 0.35F, 0}, pedals{-0.10F, 0.30F, 0}, seat{-0.24F, 0.80F, 0}, head{0.36F, 0.84F, 0}, low_head{0.39F, 0.72F, 0}, front{kApart, 0.35F, 0};
    bar(out, paint, pedals, seat, 0.017F), bar(out, paint, seat - Vec3{-0.02F, 0.06F, 0}, head, 0.016F), bar(out, paint, pedals, low_head, 0.019F), bar(out, paint, low_head, head, 0.019F);
    for (const float z : {-0.05F, 0.05F}) {
        bar(out, paint, back + Vec3{0, 0, z}, pedals + Vec3{0, 0, z * 0.6F}, 0.010F, 6), bar(out, paint, back + Vec3{0, 0, z}, seat - Vec3{0, 0.1F, 0}, 0.009F, 6), bar(out, paint, front + Vec3{0, 0, z}, low_head, 0.012F, 6);
    }
    bar(out, Stuff::steel, seat, seat + Vec3{-0.03F, 0.13F, 0}, 0.013F, 6), bar(out, Stuff::steel, head, head + Vec3{-0.03F, 0.14F, 0}, 0.013F, 6);
    box(out, Stuff::black, f, {-0.40F, 0.925F, -0.07F}, {-0.14F, 0.965F, 0.07F});
    bars(out, Stuff::black, std::array<Vec3, 4>{{{0.27F, 0.99F, -0.30F}, {0.33F, 0.98F, -0.14F}, {0.33F, 0.98F, 0.14F}, {0.27F, 0.99F, 0.30F}}}, 0.013F, 6);
    turned(out, Stuff::steel, {pedals + Vec3{0, 0, 0.05F}, {1, 0, 0}, {0, 0, 1}, {0, -1, 0}}, {{0.09F, 0}, {0.09F, 0.006F}, {0, 0.008F}}, 14);
    return out;
}

Solid pigeon(bool pecks) {  // looks to the right
    Solid out;
    const float down = pecks ? 0.35F : -0.35F;  // how its body leans
    const Vec3 along{std::cos(down), -std::sin(down), 0}, side{0, 0, 1};
    const Front body{{0, 0.115F, 0}, side, along, cross(side, along)};
    turned(out, Stuff::pigeon_grey, body, {{0, -0.13F}, {0.030F, -0.11F}, {0.055F, -0.05F}, {0.060F, 0.01F}, {0.045F, 0.07F}, {0.022F, 0.11F}, {0, 0.12F}}, 9);
    box(out, Stuff::front_dark, body, {-0.022F, -0.20F, -0.008F}, {0.022F, -0.08F, 0.008F});
    const Vec3 neck = body(0, 0.085F, 0), head = neck + (pecks ? Vec3{0.05F, -0.055F, 0} : Vec3{0.03F, 0.06F, 0});
    bar(out, Stuff::front_dark, neck, head, 0.021F, 7);
    turned(out, Stuff::front_dark, {head - Vec3{0, 0.024F, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, {{0, 0}, {0.018F, 0.008F}, {0.024F, 0.024F}, {0.016F, 0.042F}, {0, 0.05F}}, 8);
    for (const float z : {-0.02F, 0.02F}) {
        bar(out, Stuff::sign_red, {0, 0.07F, z}, {0.005F, 0, z}, 0.004F, 4);
    }
    return out;
}

}  // namespace

void build_bicycles(Town& to) {
    std::array<Stamp, 3> all{{{.name = "bicycles", .solid = bicycle(Stuff::black), .stands = {}}, {.name = "bicycles", .solid = bicycle(Stuff::hoarding), .stands = {}}, {.name = "bicycles", .solid = bicycle(Stuff::sign_white), .stands = {}}}};
    const auto rails = std::ranges::find(to.stamps, "bicycle rails", &Stamp::name);
    if (rails == to.stamps.end()) {
        return;
    }
    std::uint32_t number = 0;
    for (const Stand& rail : rails->stands) {
        for (const float side : {-0.24F, 0.24F}) {
            if (++number; chance(number, 740) < 0.62F) {
                const float shifted = 0.3F * (chance(number, 741) - 0.5F), turn = rail.turn + (chance(number, 742) < 0.5F ? 0 : kTau / 2);
                const Vec3 off{shifted * std::cos(rail.turn) + side * std::sin(rail.turn), 0, side * std::cos(rail.turn) - shifted * std::sin(rail.turn)};
                all[static_cast<std::size_t>(chance(number, 743) * 2.99F)].stands.push_back({.at = rail.at + off, .turn = turn});
            }
        }
    }
    std::ranges::move(all, std::back_inserter(to.stamps));
}

void build_pigeons(Town& to, const Land& land) {
    Stamp pecking{.name = "pigeons", .solid = pigeon(true), .stands = {}}, standing{.name = "pigeons", .solid = pigeon(false), .stands = {}};
    struct Flock {
        double u, v;
    };
    std::uint32_t number = 0;
    for (const Flock& flock : {Flock{-14, 7}, {-22, 5}, {24, -33}, {5.5, -33}, {40, 22}}) {
        for (int i = 0; i < 9; ++i) {
            const auto lot = [&](std::uint32_t kind) { return static_cast<double>(chance(number, 750 + kind)); };
            ++number;
            const double away = 3.2 * std::sqrt(lot(0)), a = 6.283 * lot(1);
            const Point at = in_grid(flock.u + away * std::cos(a), flock.v + away * std::sin(a));
            const bool trodden_on = std::ranges::any_of(to.people, [&](const Passer& one) { return distance_to_line(Line{one.from, one.into}, false, at) < 0.45; });
            if (!trodden_on && land.under(at).road > 0.5F) {
                (lot(2) < 0.6 ? pecking : standing).stands.push_back({.at = {static_cast<float>(at.x), static_cast<float>(land.height(at)), static_cast<float>(at.z)}, .turn = static_cast<float>(6.283 * lot(3))});
            }
        }
    }
    to.stamps.push_back(std::move(pecking)), to.stamps.push_back(std::move(standing));
}

}  // namespace street

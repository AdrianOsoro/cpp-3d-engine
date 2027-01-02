// Federation Square (Lab Architecture Studio and Bates Smart, 2002). Outlines and heights were measured; its walls lean and its edges are crooked by rule. They are clad in
// triangles whose sides are as 1 to 2 to the root of 5: five of them make the same triangle again, larger, and so on.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "engine/tools/smooth_street/letters.hpp"
#include "engine/tools/smooth_street/signs.hpp"
#include "engine/tools/smooth_street/town.hpp"
#include "engine/tools/smooth_street/trim.hpp"

namespace street {

namespace {

// The same number for the same words, 0 to 1.
float chance(std::uint32_t a, std::uint32_t b) {
    std::uint32_t h = a * 0x9E3779B1U ^ (b + 0x85EBCA77U) * 0xC2B2AE3DU;
    h = (h ^ (h >> 15)) * 0x2C1B3C6DU, h = (h ^ (h >> 12)) * 0x297A2D39U, h ^= h >> 15;
    return static_cast<float>(h & 0xFFFFFFU) / static_cast<float>(0x1000000U);
}

using Flat = std::array<float, 2>;
struct Tile {  // with its right angle at `corner`, a short side to `near` and one twice as long to `far`
    Flat corner, near, far;
};
Flat between(Flat a, Flat b, float t) { return {std::lerp(a[0], b[0], t), std::lerp(a[1], b[1], t)}; }

// Conway's and Radin's way to cut it into five of its own kind.
std::array<Tile, 5> five(const Tile& t) {
    // The foot of the height on the longest side lies a fifth of the way from `near`.
    const Flat foot = between(t.near, t.far, 0.2F), on_long = between(t.near, t.far, 0.6F), half = between(t.corner, t.far, 0.5F), inner = between(t.corner, foot, 0.5F);
    return {{{foot, t.near, t.corner}, {inner, t.corner, half}, {inner, foot, half}, {on_long, half, foot}, {on_long, half, t.far}}};
}

struct Cladding {
    std::array<Stuff, 4> stuffs;  // each as often as its place says: the first most of all
    float gap = 0.035F;
};
constexpr Cladding kStone{{Stuff::square_stone, Stuff::zinc, Stuff::zinc_dark, Stuff::square_glass}}, kZinc{{Stuff::zinc, Stuff::zinc_dark, Stuff::square_glass, Stuff::square_stone}}, kGlass{{Stuff::square_glass, Stuff::green_glass, Stuff::square_glass, Stuff::zinc}};

// A wall with four corners anywhere, from its lower left anticlockwise. Each tile lies a little before a dark wall, at a depth of its own.
void clad(Solid& to, const std::array<Vec3, 4>& wall, const Cladding& how, std::uint32_t seed) {
    const float wide = length(wall[1] - wall[0]), high = (length(wall[3] - wall[0]) + length(wall[2] - wall[1])) / 2;
    if (wide < 0.5F || high < 0.5F) {
        return;
    }
    const Vec3 out = unit(cross(wall[1] - wall[0], wall[3] - wall[0]));
    const auto at = [&](Flat p) {
        const Vec3 low = wall[0] + (wall[1] - wall[0]) * p[0], top = wall[3] + (wall[2] - wall[3]) * p[0];
        return low + (top - low) * p[1];
    };
    // The dark wall behind is bent as the tiles are, or it would come out through them where the corners do not lie in one plane.
    constexpr int kPieces = 8;
    constexpr float kBehind = 0.03F;
    for (int j = 0; j < kPieces; ++j) {
        for (int i = 0; i < kPieces; ++i) {
            const auto knot = [&](int di, int dj) { return at({static_cast<float>(i + di) / kPieces, static_cast<float>(j + dj) / kPieces}) - out * kBehind; };
            face(to, Stuff::front_dark, {knot(0, 0), knot(1, 0), knot(1, 1)}), face(to, Stuff::front_dark, {knot(0, 0), knot(1, 1), knot(0, 1)});
        }
    }
    constexpr float kCell = 5.2F;
    const int across = std::max(1, static_cast<int>(std::lround(wide / (2 * kCell)))), up = std::max(1, static_cast<int>(std::lround(high / kCell)));
    std::uint32_t number = seed * 7919;
    const auto lay = [&](const Tile& tile, Stuff stuff, float deep) {
        const Flat middle{(tile.corner[0] + tile.near[0] + tile.far[0]) / 3, (tile.corner[1] + tile.near[1] + tile.far[1]) / 3};
        std::array<Vec3, 3> p{at(tile.corner), at(tile.near), at(tile.far)};
        const Vec3 m = at(middle);
        for (Vec3& one : p) {
            one = one + unit(m - one) * (how.gap * 1.6F);
        }
        if (dot(cross(p[1] - p[0], p[2] - p[0]), out) < 0) {
            std::swap(p[1], p[2]);
        }
        face(to, stuff, {p[0] + out * deep, p[1] + out * deep, p[2] + out * deep});
        for (std::size_t i = 0; i < 3; ++i) {
            const Vec3 a = p[i], b = p[(i + 1) % 3];
            face(to, stuff, {a, b, b + out * deep, a + out * deep});
        }
    };
    const auto pick = [&](float r) { return how.stuffs[r < 0.48F ? 0 : r < 0.72F ? 1 : r < 0.90F ? 2 : 3]; };
    for (int j = 0; j < up; ++j) {
        for (int i = 0; i < across; ++i) {
            const float x0 = static_cast<float>(i) / static_cast<float>(across), x1 = static_cast<float>(i + 1) / static_cast<float>(across), y0 = static_cast<float>(j) / static_cast<float>(up), y1 = static_cast<float>(j + 1) / static_cast<float>(up);
            const bool other = (i + j) % 2 == 1;
            const std::array<Tile, 2> large = other ? std::array<Tile, 2>{{{{x0, y0}, {x0, y1}, {x1, y0}}, {{x1, y1}, {x1, y0}, {x0, y1}}}} : std::array<Tile, 2>{{{{x1, y0}, {x1, y1}, {x0, y0}}, {{x0, y1}, {x0, y0}, {x1, y1}}}};
            for (const Tile& big : large) {
                const Stuff common = pick(chance(seed, ++number));
                for (const Tile& tile : five(big)) {
                    const float r = chance(seed, ++number);
                    const Stuff stuff = r < 0.55F ? common : pick(chance(seed + 1, number));
                    const float deep = 0.06F + 0.16F * chance(seed + 2, number);
                    if (chance(seed + 3, number) < 0.45F) {
                        for (const Tile& small : five(tile)) {
                            lay(small, chance(seed + 4, ++number) < 0.7F ? stuff : pick(chance(seed + 5, number)), deep);
                        }
                    } else {
                        lay(tile, stuff, deep);
                    }
                }
            }
        }
    }
}

// A block whose walls lean by up to `lean` metres at the top, and whose upper edge goes up and down by `crooked`.
void shard(Solid& to, std::span<const Point> outline, double low, double high, const Cladding& how, float lean, float crooked, std::uint32_t seed) {
    const Line plan = tidy(Line(outline.begin(), outline.end()), 0.6);
    const std::size_t count = plan.size();
    if (count < 3) {
        return;
    }
    const Point middle = middle_of(plan);
    Line top;
    std::vector<float> tops;
    for (std::size_t i = 0; i < count; ++i) {
        const auto n = static_cast<std::uint32_t>(i);
        const Point away = unit(plan[i] - middle), aside = right_of(away);
        top.push_back(plan[i] + away * static_cast<double>((chance(seed, n) - 0.55F) * 2 * lean) + aside * static_cast<double>((chance(seed + 9, n) - 0.5F) * lean));
        tops.push_back(static_cast<float>(high) - crooked * chance(seed + 17, n));
    }
    const auto at = [](Point p, float y) { return Vec3{static_cast<float>(p.x), y, static_cast<float>(p.z)}; };
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t j = (i + 1) % count;
        clad(to, {at(plan[i], static_cast<float>(low)), at(plan[j], static_cast<float>(low)), at(top[j], tops[j]), at(top[i], tops[i])}, how, seed * 31 + static_cast<std::uint32_t>(i));
    }
    for (const auto& t : triangles_of(top)) {
        face(to, Stuff::zinc_dark, {at(top[t[0]], tops[t[0]]), at(top[t[1]], tops[t[1]]), at(top[t[2]], tops[t[2]])});
    }
}

}  // namespace

void build_square(Town& to, const MapCut& cut, const Land& land) {
    struct Own {
        std::int64_t structure;
        const Cladding* how;
        float lean, crooked;
    };
    constexpr double kLeast = 60;  // square metres: smaller steps in the measured roof are left out
    for (const Own& own : {Own{806667, &kZinc, 1.2F, 2.0F}, {805928, &kStone, 1.6F, 3.0F}, {805929, &kZinc, 1.6F, 2.5F}, {816359, &kStone, 1.2F, 2.5F}, {816815, &kZinc, 1.5F, 2.5F}, {812338, &kZinc, 1.5F, 2.5F}}) {
        Built house{.name = "square " + std::to_string(own.structure), .solid = {}};
        // Of slices that lie on each other only the outermost walls are seen: each stands from the ground, and the narrower ones reach higher.
        std::uint32_t seed = static_cast<std::uint32_t>(own.structure);
        for (const Slice& s : cut.slices) {
            if (s.structure != own.structure || area_of(s.outline) < kLeast) {
                continue;
            }
            double low = s.low;
            if (s.low <= s.foot + 0.5) {
                for (const Point p : s.outline) {
                    low = std::min(low, land.height(p) - 0.4);
                }
            } else {
                low -= 2.5;  // behind the crooked edge of the one below
            }
            shard(house.solid, s.outline, low, s.high, *own.how, own.lean * (s.low <= s.foot + 0.5 ? 1.0F : 0.4F), own.crooked, ++seed);
        }
        to.built.push_back(std::move(house));
    }
    // The corner at the crossing. What was measured in 2023 was the shed over the building site of the new railway. In its place stand a shard of glass and one of zinc, as high
    // as the lower part of that outline: made up.
    Built corner{.name = "square corner", .solid = {}};
    shard(corner.solid, std::array{in_grid(27, 6), in_grid(26, 17), in_grid(39, 20), in_grid(43, 7)}, 7.6, 19.6, kGlass, 1.4F, 3.5F, 5);
    shard(corner.solid, std::array{in_grid(44.5, 5.5), in_grid(41, 19), in_grid(53, 27), in_grid(61, 24), in_grid(62, 11)}, 7.8, 21.5, kZinc, 1.5F, 4.0F, 11);
    write(corner.solid, Stuff::sign_white, front_along(in_grid(26.0, 7.0), in_grid(25.2, 16.5), 10.2).moved(4.7F, 0, 0.9F), sign("square"), 1.0F, 0.08F);
    to.built.push_back(std::move(corner));
    // The glass hall between the two long houses.
    Built hall{.name = "square hall", .solid = {}};
    shard(hall.solid, std::array{in_grid(120.3, 16), in_grid(122, 60), in_grid(128.5, 60), in_grid(127, 14)}, 9.5, 27, kGlass, 0.4F, 1.0F, 23);
    to.built.push_back(std::move(hall));
}

}  // namespace street

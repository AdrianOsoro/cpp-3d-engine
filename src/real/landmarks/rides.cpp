// Two rides of Luna Park in St Kilda: the carousel of 1913 with its 60 horses in four rows (Victorian Heritage Database,
// H0938), and the Ghost Train of 1934. What the pavilion and the front of the train look like is a guess.
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string_view>

#include "real/landmarks/landmarks.hpp"
#include "real/landmarks/pieces.hpp"

namespace real::built {

namespace {

bool in_luna_park(const Job& j) {
    constexpr double kX = 1620, kZ = 5390, kAround = 90;
    return std::abs(j.shape.x0 - kX) < kAround && std::abs(j.shape.z0 - kZ) < kAround;
}

}  // namespace

bool build_carousel(Job& j) {
    if (j.b.name != "Carousel" || !in_luna_park(j)) {
        return false;
    }
    World& w = j.world;
    const Frame f = frame_of(j.b.outline);
    const Point c{f.cx, f.cz};
    const double radius = std::min(f.half_u, f.half_v) - 0.3;
    const auto put = [&](int x, int h, int z, std::string_view block) {
        if (w.inside(x, j.base + h, z)) {
            w.set(x, j.base + h, z, w.id(block));
        }
    };
    constexpr int kEaves = 6, kPosts = 12;
    constexpr double kMachine = 2.6;
    const double deck = radius - 2.4;
    each_column(w, c, radius + 1, [&](int x, int z) {
        const double dx0 = x + 0.5 - c.x, dz0 = z + 0.5 - c.z, r = std::hypot(dx0, dz0);
        const double part = std::atan2(dz0, dx0) / (2 * std::numbers::pi) + 0.5;
        if (r > radius) {
            return;
        }
        for (int y = std::min(j.base, ground_y(j.tile, x, z)); y <= j.base; ++y) {
            w.set(x, y, z, w.id("smooth_stone"));
        }
        for (int h = 1; h < kEaves; ++h) {
            put(x, h, z, "air");
        }
        // The striped roof rises to a point; bulbs run round its edge.
        const bool stripe = static_cast<int>(part * 24) % 2 == 0;
        const int up = static_cast<int>((radius - r) * 0.55);
        put(x, kEaves + up, z, stripe ? "red_concrete" : "white_concrete");
        if (r > radius - 1.1) {
            put(x, kEaves, z, static_cast<int>(part * 60) % 3 == 0 ? "ochre_froglight[axis=y]" : "yellow_concrete");
        } else if (up > 0) {
            put(x, kEaves + up - 1, z, r < deck && static_cast<int>(r) % 4 == 1 ? "sea_lantern" : "smooth_sandstone");
        }
        if (r < deck) {
            put(x, 1, z, "spruce_slab[type=bottom,waterlogged=false]");
        }
        if (r < kMachine) {
            // Mirrors and painted panels round the engine and the organ.
            for (int h = 1; h < kEaves + up; ++h) {
                put(x, h, z, h == 1 || h == 5 ? "red_concrete" : h == 3 && static_cast<int>(part * 16) % 2 == 0 ? "light_blue_stained_glass" : "yellow_concrete");
            }
        }
    });
    for (int n = 0; n < kPosts; ++n) {
        const double a = 2 * std::numbers::pi * n / kPosts;
        const int x = static_cast<int>(std::floor(c.x + (radius - 0.8) * std::cos(a))), z = static_cast<int>(std::floor(c.z + (radius - 0.8) * std::sin(a)));
        for (int h = 1; h < kEaves; ++h) {
            put(x, h, z, "birch_fence");
        }
    }
    // Four rows, 60 horses, each on its pole.
    static constexpr std::array<int, 4> kRows{10, 13, 17, 20};
    static constexpr std::array<std::string_view, 5> kCoats{"white_wool", "brown_wool", "light_gray_wool", "black_wool", "white_wool"};
    for (std::size_t row = 0; row < kRows.size(); ++row) {
        const double r = kMachine + 1.2 + (deck - kMachine - 1.6) * static_cast<double>(row) / 3.0;
        for (int n = 0; n < kRows[row]; ++n) {
            const double a = 2 * std::numbers::pi * (n + 0.5 * static_cast<double>(row % 2)) / kRows[row];
            const int x = static_cast<int>(std::floor(c.x + r * std::cos(a))), z = static_cast<int>(std::floor(c.z + r * std::sin(a)));
            const int rises = (n + static_cast<int>(row)) % 2;
            for (int h = 1; h < kEaves; ++h) {
                put(x, h, z, h == 2 + rises ? kCoats[static_cast<std::size_t>(n) % kCoats.size()] : "birch_fence");
            }
        }
    }
    rod(w, c, j.base + kEaves + static_cast<int>(radius * 0.55), 2);
    return true;
}

void crown_ghost_train(Job& j) {
    if (j.b.name != "Ghost Train" || !in_luna_park(j)) {
        return;
    }
    // A dark board on the roof with a pale ghost and two lit eyes in its middle, over the long side that looks into the park.
    static constexpr std::array<std::string_view, 8> kGhost{"....###....", "...#####...", "..#o##o##..", "..#######..", "..###o###..", ".#########.", ".#########.", ".#.##.##.#."};
    const Frame f = frame_of(j.b.outline);
    const int roof = j.base + j.high;
    const double east = f.x(0, 1) > f.x(0, -1) ? 1 : -1;
    const int x = static_cast<int>(std::floor(f.x(0, east * (f.half_v - 2)))), middle = static_cast<int>(std::floor(f.z(0, east * (f.half_v - 2))));
    constexpr int kSide = 7;
    for (int n = -kSide; n <= kSide; ++n) {
        const int z = middle - n;
        for (int h = 0; h <= 9; ++h) {
            const bool rim = std::abs(n) == kSide || h == 0 || h == 9;
            const int column = n + 5;
            const char mark = !rim && column >= 0 && column < 11 && h <= 8 ? kGhost[static_cast<std::size_t>(8 - h)][static_cast<std::size_t>(column)] : '.';
            if (j.world.inside(x, roof + h, z)) {
                j.world.set(x, roof + h, z, j.id(rim ? "purple_concrete" : mark == '#' ? "white_concrete" : mark == 'o' ? "lime_concrete" : "black_concrete"));
            }
        }
    }
}

}  // namespace real::built

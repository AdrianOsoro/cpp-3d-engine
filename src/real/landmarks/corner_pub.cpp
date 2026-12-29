// The pub on the corner opposite Flinders Street Station: large letters on frames on its roof, as commercial signs have
// stood there since the 1920s, and the red glazed tiles along the foot of its walls (Victorian Heritage Database, H0708).
// The letters and colours of the signs are a guess; no real advertisement is copied.
#include <array>
#include <cmath>
#include <string_view>

#include "real/landmarks/landmarks.hpp"
#include "real/landmarks/pieces.hpp"

namespace real::built {

namespace {

constexpr std::array<std::string_view, 7> kLarge{"#...#..##...#####", "#...#.#..#.....#.", ".#.#..#.#......#.", "..#....#.......#.", "..#...#.#.#....#.", "..#...#..#..#..#.", "..#....##.#..##.."};
constexpr std::array<std::string_view, 5> kSmall{"#.#..#...##", "#.#.#.#...#", ".#...#....#", ".#..#.#.#.#", ".#...##..#."};

}  // namespace

void crown_corner_pub(Job& j) {
    if (j.b.name != "Young & Jacksons") {
        return;
    }
    World& w = j.world;
    if (j.lowest == 0) {
        const BlockId tiles = w.id("red_terracotta");
        for (const WallSpot& s : j.shape.walls) {
            const BlockId now = w.inside(s.x, j.base + 1, s.z) ? w.get(s.x, j.base + 1, s.z) : air;
            if (now != air && !w.state(now).contains("door") && !w.state(now).contains("glass")) {
                w.set(s.x, j.base + 1, s.z, tiles);
            }
        }
        return;
    }
    const Frame f = frame_of(j.b.outline);
    const int roof = j.base + j.high;
    const BlockId ground = w.id("green_terracotta"), letter = w.id("white_concrete"), edge = w.id("yellow_terracotta"), leg = w.id("iron_bars"), lamp = w.id("sea_lantern");
    // One column of a board: legs, then the picture between two edges.
    const auto column = [&](int x, int z, int n, const auto& rows) {
        const int wide = static_cast<int>(rows.front().size()), high = static_cast<int>(rows.size());
        const bool side = n < 0 || n >= wide;
        for (int h = 1; h <= 2; ++h) {
            if (n % 3 == 0 || side) {
                w.set(x, roof + h, z, leg);
            }
        }
        for (int h = -1; h <= high; ++h) {
            const bool rim = side || h < 0 || h == high;
            w.set(x, roof + 4 + h, z, rim ? (n % 4 == 0 && h < 0 ? lamp : edge) : rows[static_cast<std::size_t>(high - 1 - h)][static_cast<std::size_t>(n)] == '#' ? letter : ground);
        }
    };
    // The house stands aslant, but the boards look straight south and east: letters on a slanted wall fall apart into steps.
    // Along Flinders Street, read from the south; along Swanston Street, read from the east.
    const int cx = static_cast<int>(std::floor(f.cx)), cz = static_cast<int>(std::floor(f.cz));
    for (int n = -1; n <= static_cast<int>(kLarge.front().size()); ++n) {
        column(cx - 13 + n, cz + 4, n, kLarge);
    }
    for (int n = -1; n <= static_cast<int>(kSmall.front().size()); ++n) {
        column(cx + 9, cz + 2 - n, n, kSmall);
    }
}

}  // namespace real::built

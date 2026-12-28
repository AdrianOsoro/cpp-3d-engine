// Bathing boxes on the beaches of the bay: one small painted timber room each, in the true row of the map. An outline of two and
// a half metres that stands askew would turn into a ragged heap of blocks, so each box is squared to the blocks at its true middle.
#include "real/bush/huts.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "real/survey.hpp"

namespace real::bush {

namespace {

// The way to the water: where the land falls most. The map knows no doors here, and every box looks at the sea.
Dir seaward(const built::Job& j, int x, int z) {
    Dir best = Dir::west;
    int lowest = 1 << 20;
    for (const Dir d : {Dir::west, Dir::south, Dir::north, Dir::east}) {
        int sum = 0;
        for (const int step : {6, 10, 14, 18}) {
            sum += ground_y(j.tile, x + dx(d) * step, z + dz(d) * step);
        }
        if (sum < lowest) {
            lowest = sum, best = d;
        }
    }
    return best;
}

}  // namespace

bool build_beach_hut(built::Job& j) {
    if (j.b.sort != "beach_hut") {
        return false;
    }
    constexpr double kLargest = 40;  // square metres: what is larger is a kiosk or a club
    if (j.shape.area > kLargest) {
        return false;
    }
    World& world = j.world;
    const built::Frame f = built::frame_of(j.b.outline);
    const int mx = column(f.cx), mz = column(f.cz);
    const Dir sea = seaward(j, mx, mz), side = dx(sea) != 0 ? Dir::south : Dir::east;
    const Dir land = dx(sea) != 0 ? (sea == Dir::west ? Dir::east : Dir::west) : (sea == Dir::north ? Dir::south : Dir::north);
    Rng rng(hash_at(0xe01, mx, 0, mz));

    // Every owner paints their box. These are plain fields, stripes and frames, none of them a true box's picture.
    static constexpr std::array kPaint{"red", "blue", "yellow", "lime", "cyan", "orange", "light_blue", "pink", "white", "green", "magenta", "purple"};
    const std::string one = kPaint[static_cast<std::size_t>(rng.pick(0, static_cast<int>(kPaint.size()) - 1))];
    std::string two = one == "white" ? "blue" : "white";
    if (rng.chance(0.35)) {
        two = kPaint[static_cast<std::size_t>(rng.pick(0, static_cast<int>(kPaint.size()) - 1))];
        two = two == one ? "white" : two;
    }
    const BlockId main = j.id(one + "_concrete"), other = j.id(two + "_concrete"), boards = j.id("spruce_planks"), inside = j.id("birch_planks");
    const int pattern = rng.pick(0, 3);  // plain with a frame, bands, upright stripes, a painted gable
    static constexpr std::array kDoors{"birch", "spruce", "oak", "dark_oak"};
    const std::string wood = kDoors[static_cast<std::size_t>(rng.pick(0, static_cast<int>(kDoors.size()) - 1))];

    constexpr int kDeep = 4, kWall = 3;  // columns from front to back; courses of the walls
    const auto name = [](Dir d) { return std::string(d == Dir::north ? "north" : d == Dir::south ? "south" : d == Dir::east ? "east" : "west"); };
    int base = -1000;
    for (int v = 0; v < kDeep; ++v) {
        for (int u = -1; u <= 1; ++u) {
            base = std::max(base, ground_y(j.tile, mx + dx(side) * u + dx(land) * (v - 1), mz + dz(side) * u + dz(land) * (v - 1)));
        }
    }
    base += 1;  // the floor lies on stumps over the sand
    const auto put = [&](int u, int h, int v, BlockId block) {
        const int x = mx + dx(side) * u + dx(land) * (v - 1), z = mz + dz(side) * u + dz(land) * (v - 1);
        if (j.mine(x, z)) {
            world.set(x, base + h, z, block);
        }
    };
    for (int v = 0; v < kDeep; ++v) {
        for (int u = -1; u <= 1; ++u) {
            const int x = mx + dx(side) * u + dx(land) * (v - 1), z = mz + dz(side) * u + dz(land) * (v - 1);
            for (int y = ground_y(j.tile, x, z); y < base; ++y) {
                put(u, y - base, v, boards);
            }
            put(u, 0, v, boards);
            const bool wall = u != 0 || v == 0 || v == kDeep - 1, corner = u != 0 && (v == 0 || v == kDeep - 1);
            for (int h = 1; h <= kWall; ++h) {
                const bool second = pattern == 0 ? corner : pattern == 1 ? h % 2 == 0 : pattern == 2 ? (u + v) % 2 == 0 : false;
                put(u, h, v, wall ? (second ? other : main) : air);
            }
        }
        // The roof is of iron sheet: two slopes that meet in a ridge from front to back.
        put(-1, kWall + 1, v, j.id("smooth_stone_slab[type=bottom,waterlogged=false]"));
        put(1, kWall + 1, v, j.id("smooth_stone_slab[type=bottom,waterlogged=false]"));
        put(0, kWall + 1, v, v == 0 || v == kDeep - 1 ? other : inside);
        put(0, kWall + 2, v, j.id("smooth_stone_slab[type=bottom,waterlogged=false]"));
    }
    const std::string door = wood + "_door[facing=" + name(land) + ",hinge=left,open=false,powered=false,half=";
    put(0, 1, 0, j.id(door + "lower]"));
    put(0, 2, 0, j.id(door + "upper]"));
    put(0, 1, kDeep - 2, j.id("barrel[facing=up,open=false]"));
    put(0, 3, kDeep - 2, j.id("lantern[hanging=true,waterlogged=false]"));
    // Steps down to the sand.
    const int fx = mx + dx(land) * -2, fz = mz + dz(land) * -2;
    int y = base;
    for (int step = 0; step < 4 && y > ground_y(j.tile, fx - dx(land) * step, fz - dz(land) * step); ++step, --y) {
        put(0, y - base, -1 - step, j.id("spruce_stairs[facing=" + name(land) + ",half=bottom,shape=straight,waterlogged=false]"));
        for (int under = y - 1; under > ground_y(j.tile, fx - dx(land) * step, fz - dz(land) * step); --under) {
            put(0, under - base, -1 - step, boards);
        }
    }
    return true;
}

}  // namespace real::bush

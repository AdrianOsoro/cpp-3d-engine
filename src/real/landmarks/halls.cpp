// Roofs that carry themselves over railways and markets: no walls, only what holds them up.
#include <array>
#include <cmath>
#include <numbers>

#include "real/landmarks/landmarks.hpp"
#include "real/landmarks/pieces.hpp"

namespace real::built {

namespace {

bool on_rails(const Tile& tile, int x, int z) {
    constexpr double kClear = 3;
    for (const Way& way : tile.ways) {
        if ((way.kind == WayKind::train || way.kind == WayKind::tram) && way.points.size() > 1 && distance_to(way.points, x + 0.5, z + 0.5) < kClear) {
            return true;
        }
    }
    return false;
}

}  // namespace

// Southern Cross: the railway's hall lies open under a roof that rises and falls like dunes. The survey gives its outline
// and its lowest and highest places; the length of the waves is a guess.
bool build_southern_cross(Job& j) {
    if (j.b.name != "Southern Cross" || j.shape.area < 20000) {
        return false;
    }
    if (j.lowest == 0) {
        return true;  // platforms and rails are there already
    }
    const Frame f = frame_of(j.b.outline);
    const Shape& s = j.shape;
    World& w = j.world;
    const BlockId skin = j.id("light_gray_concrete"), rib = j.id("white_concrete"), light = j.id("sea_lantern"), pane = j.id("light_gray_stained_glass"), post = j.id("light_gray_concrete");
    constexpr double kWave = 38;
    constexpr int kPosts = 19;
    const double swing = (j.high - j.lowest) / 2.0;
    for (int z = std::max(s.z0, w.z0()); z < std::min(s.z0 + s.d, w.z0() + region_size); ++z) {
        for (int x = std::max(s.x0, w.x0()); x < std::min(s.x0 + s.w, w.x0() + region_size); ++x) {
            if (s.cell(x, z) == Cell::outside || j.field.owner(x, z) != j.index) {
                continue;
            }
            const double u = f.u(x + 0.5, z + 0.5), v = f.v(x + 0.5, z + 0.5);
            const double wave = std::cos(u / kWave * 2 * std::numbers::pi) * (0.65 + 0.35 * std::cos(v / kWave * 2 * std::numbers::pi));
            const int y = j.base + j.lowest + static_cast<int>(std::lround(swing * (1 + wave)));
            const bool crest = std::abs(std::remainder(u, kWave)) < 1.2, ribs = std::abs(std::remainder(v, 6.0)) < 0.5;
            w.set(x, y, z, crest ? pane : ribs ? rib : skin);
            w.set(x, y - 1, z, s.cell(x, z) == Cell::wall || ribs ? rib : (x % 7 == 0 && z % 7 == 0) ? light : air);
            const double pu = std::remainder(u + kPosts, static_cast<double>(kPosts) * 2), pv = std::remainder(v, static_cast<double>(kPosts));
            if (std::abs(pu) < 0.75 && std::abs(pv) < 0.75 && !on_rails(j.tile, x, z)) {
                for (int below = ground_y(j.tile, x, z) + 1; below < y - 1; ++below) {
                    w.set(x, below, z, post);
                }
            }
        }
    }
    return true;
}

// Queen Victoria Market's open sheds: the map draws all rows as one outline without a name. Each row has a ridge along it, on
// posts, with stalls below.
bool build_market_sheds(Job& j) {
    constexpr std::int64_t kSheds = 9'007'199'254'765'597;
    if (j.b.id != kSheds) {
        return false;
    }
    constexpr int kEaves = 4, kRow = 16, kApart = 8, kWidest = 24;
    const Shape& s = j.shape;
    World& w = j.world;
    const BlockId sheet = j.id("light_gray_concrete"), other = j.id("white_concrete"), beam = j.id("spruce_planks"), post = j.id("dark_oak_fence"), lamp = j.id("sea_lantern"), floor = j.id("smooth_stone");
    const std::array goods{j.id("red_wool"), j.id("green_wool"), j.id("orange_wool"), j.id("yellow_wool"), j.id("hay_block"), j.id("melon"), j.id("pumpkin"), j.id("barrel[facing=up,open=false]")};
    const auto to_edge = [&](int x, int z, int step) {
        int n = 1;
        while (n <= kWidest && s.cell(x, z + n * step) != Cell::outside) {
            ++n;
        }
        return n;
    };
    for (int z = std::max(s.z0, w.z0()); z < std::min(s.z0 + s.d, w.z0() + region_size); ++z) {
        for (int x = std::max(s.x0, w.x0()); x < std::min(s.x0 + s.w, w.x0() + region_size); ++x) {
            if (s.cell(x, z) == Cell::outside || j.field.owner(x, z) != j.index) {
                continue;
            }
            const int north = to_edge(x, z, -1), south = to_edge(x, z, 1);
            const int in = north + south > kWidest ? 1 + kRow / 2 - std::abs(((z % kRow) + kRow) % kRow - kRow / 2) : std::min(north, south);
            const int rise = (in - 1) / 2, roof = j.base + kEaves + 1 + rise, ground = ground_y(j.tile, x, z);
            w.set(x, ground, z, floor);
            w.set(x, roof, z, x % 6 == 0 ? other : sheet);
            const bool across = x % kApart == 0;
            if (across) {
                w.set(x, roof - 1, z, z % 5 == 0 && in > 2 ? lamp : beam);
            }
            if (across && in == 2) {
                for (int y = ground + 1; y < roof - 1; ++y) {
                    w.set(x, y, z, post);
                }
            } else if (in == 5 && ((x % kApart) + kApart) % kApart > 2) {
                // The table of a stall, with what it sells; four columns belong to one.
                const std::uint64_t what = hash_at(j.seed, x >> 3, 0, z);
                w.set(x, ground + 1, z, goods[what % goods.size()]);
            }
        }
    }
    return true;
}

}  // namespace real::built

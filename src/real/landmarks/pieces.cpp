#include "real/landmarks/pieces.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace real::built {

void each_column(const World& world, Point c, double reach, const std::function<void(int, int)>& act) {
    for (int z = std::max(world.z0(), static_cast<int>(std::floor(c.z - reach))); z <= std::min(world.z0() + region_size - 1, static_cast<int>(std::ceil(c.z + reach))); ++z) {
        for (int x = std::max(world.x0(), static_cast<int>(std::floor(c.x - reach))); x <= std::min(world.x0() + region_size - 1, static_cast<int>(std::ceil(c.x + reach))); ++x) {
            act(x, z);
        }
    }
}

namespace {

double from(Point c, int x, int z) { return std::hypot(x + 0.5 - c.x, z + 0.5 - c.z); }
// 0 to 1 within one of n equal parts of the circle.
double within(Point c, int x, int z, int n) {
    const double t = (std::atan2(z + 0.5 - c.z, x + 0.5 - c.x) / (2 * std::numbers::pi) + 1) * n;
    return t - std::floor(t);
}

}  // namespace

void drum(World& world, Point c, double radius, int y, int high, const std::string& wall, const std::string& trim, const std::string& glass, int windows) {
    const BlockId w = world.id(wall), t = world.id(trim), g = world.id(glass);
    each_column(world, c, radius + 1.5, [&](int x, int z) {
        const double r = from(c, x, z), at = within(c, x, z, windows);
        if (r > radius + 0.9) {
            return;
        }
        if (r > radius) {
            world.set(x, y + high, z, t);  // the cornice
            return;
        }
        for (int h = 1; h <= high; ++h) {
            const bool shell = r > radius - 1.2;
            world.set(x, y + h, z, !shell ? (h == high ? t : air) : h == 1 || h == high || at < 0.3 ? t : h < high - 1 ? g : w);
        }
    });
}

void dome(World& world, Point c, double radius, int y, int high, const std::string& skin, const std::string& rib, int ribs) {
    const BlockId s = world.id(skin), b = world.id(rib);
    const auto width = [&](double h) { return h >= high ? 0.0 : radius * std::sqrt(1 - (h / high) * (h / high)); };
    each_column(world, c, radius + 1, [&](int x, int z) {
        const double r = from(c, x, z);
        for (int h = 1; h <= high; ++h) {
            const double here = width(h - 1), above = width(h);
            if (r <= std::max(here, 0.71)) {
                world.set(x, y + h, z, r >= std::min(above, here - 1.2) - 0.3 ? (within(c, x, z, ribs) < 0.12 ? b : s) : air);
            }
        }
    });
}

void spire(World& world, const Turned& t, double half, int y, int high, bool eight_sided, const std::string& skin, const std::string& edge) {
    const BlockId s = world.id(skin), e = world.id(edge);
    each_column(world, t.c, half * 1.5 + 1, [&](int x, int z) {
        const double u = std::abs(t.u(x, z)), v = std::abs(t.v(x, z)), slant = (u + v) * 0.7071;
        const double off = eight_sided ? std::max({u, v, slant}) : std::max(u, v);
        for (int h = 1; h <= high; ++h) {
            const double wide = std::max(0.72, half * (1 - (h - 1.0) / high));
            if (off <= wide) {
                const bool corner = eight_sided ? std::abs(std::max(u, v) - slant) < 0.3 && off > wide - 1 : u > wide - 1 && v > wide - 1;
                world.set(x, y + h, z, corner ? e : s);
            }
        }
    });
}

void belfry(World& world, const Turned& t, double half, int y, int high, const std::string& wall, const std::string& trim) {
    const BlockId w = world.id(wall), b = world.id(trim), dark = world.id("gray_stained_glass"), floor = world.id("smooth_stone");
    each_column(world, t.c, half * 1.5 + 1, [&](int x, int z) {
        const double u = std::abs(t.u(x, z)), v = std::abs(t.v(x, z)), off = std::max(u, v), low = std::min(u, v);
        if (off > half) {
            return;
        }
        const bool shell = off > half - 1.3, corner = low > half - 2;
        for (int h = 1; h <= high; ++h) {
            const int down = high - h;
            // Two storeys of twin openings, the upper ones taller.
            const bool opening = !corner && low > 0.7 && low < half * 0.55 && ((down >= 3 && down < 10) || (down >= 14 && down < 19));
            world.set(x, y + h, z, !shell ? (down == 0 || down == 12 ? floor : air) : corner || down == 0 || down == 11 || down == 21 ? b : opening ? dark : w);
        }
        if (corner && shell && low > half - 1.3) {
            world.set(x, y + high + 1, z, b);
            world.set(x, y + high + 2, z, b);
        }
    });
}

void steel_net(World& world, Point c, double skirt, double needle, int y, int high) {
    const BlockId steel = world.id("white_concrete"), light = world.id("sea_lantern");
    constexpr int kStrands = 8;
    constexpr double kTwist = 9;  // blocks up from one crossing to the next
    each_column(world, c, skirt + 1, [&](int x, int z) {
        const double r = from(c, x, z);
        for (int h = 1; h <= high; ++h) {
            const double up = static_cast<double>(h) / high, wide = (skirt - needle) * std::exp(-up * 8) + needle * (1 - up) + 0.5;
            const double next = (skirt - needle) * std::exp(-(up + 1.0 / high) * 8) + needle * (1 - up) + 0.5;
            if (r > wide || r < std::min(next, wide - 1) - 0.2) {
                continue;
            }
            const double turn = (std::atan2(z + 0.5 - c.z, x + 0.5 - c.x) / (2 * std::numbers::pi) + 1) * kStrands;
            const auto near = [&](double t) { return std::abs(t - std::round(t)) * 2 * std::numbers::pi * std::max(r, 0.5) / kStrands < 0.62; };
            if (wide < 1.8 || near(turn + h / kTwist) || near(turn - h / kTwist)) {
                world.set(x, y + h, z, h % 18 == 0 && wide < 4 ? light : steel);
            }
        }
    });
}

void rod(World& world, Point c, int y, int high) {
    const int x = static_cast<int>(std::floor(c.x)), z = static_cast<int>(std::floor(c.z));
    for (int h = 1; h < high; ++h) {
        world.set(x, y + h, z, world.id("iron_bars"));
    }
    world.set(x, y + high, z, world.id("waxed_lightning_rod[facing=up,powered=false,waterlogged=false]"));
}

void clocks(World& world, const Turned& t, double half, int y) {
    const BlockId white = world.id("white_concrete"), black = world.id("black_concrete"), rim = world.id("smooth_sandstone");
    each_column(world, t.c, half * 1.5 + 1, [&](int x, int z) {
        const double u = t.u(x, z), v = t.v(x, z);
        const bool face_u = std::abs(u) > half - 1.1 && std::abs(u) <= half, face_v = std::abs(v) > half - 1.1 && std::abs(v) <= half;
        if (std::max(std::abs(u), std::abs(v)) > half || face_u == face_v) {
            return;
        }
        const int a = static_cast<int>(std::lround(face_u ? v : u));
        for (int h = -2; h <= 2; ++h) {
            if (std::abs(a) + std::abs(h) < 4 && std::abs(a) <= 2) {
                const bool hand = (a == 0 && h >= 0 && h < 2) || (a == 1 && h == 0);
                world.set(x, y + h, z, std::abs(a) == 2 || std::abs(h) == 2 ? rim : hand ? black : white);
            }
        }
    });
}

}  // namespace real::built

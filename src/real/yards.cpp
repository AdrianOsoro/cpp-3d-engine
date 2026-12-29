// What lies round a house of its own: a garage at its side where there is room, a drive, a path to the door and a fence
// along the footpath. The map has none of it; only the free ground tells what fits.
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "real/site.hpp"

namespace real::built {

namespace {

constexpr float kFenceFrom = 4.2F;  // from the kerb: behind the footpath
constexpr int kFarthest = 22;       // a house further back has no front fence of its own
constexpr double kStripWide = 2.5, kStripDeep = 5;
constexpr int kGarageWide = 5, kGarageDeep = 7, kGarageHigh = 3;

struct Garden {
    Job& j;
    const std::function<bool(int, int)>& sure;

    int x(double u, double v) const { return static_cast<int>(std::floor(j.axis.ox + u * j.axis.tx + v * j.axis.ix)); }
    int z(double u, double v) const { return static_cast<int>(std::floor(j.axis.oz + u * j.axis.tz + v * j.axis.iz)); }
    bool free(int cx, int cz) const { return sure(cx, cz) && j.field.known(cx, cz) && j.field.owner(cx, cz) == -1; }

    // On the ground, and only where nothing but plants stands.
    void stand(int cx, int cz, int h, BlockId block) const {
        const int y = ground_y(j.tile, cx, cz);
        if (j.mine(cx, cz) && j.world.get(cx, y, cz) != air && j.world.get(cx, y + h, cz) == air) {
            j.world.set(cx, y + h, cz, block);
        }
    }
    void pave(int cx, int cz, BlockId block) const {
        const int y = ground_y(j.tile, cx, cz);
        if (j.mine(cx, cz) && free(cx, cz) && j.field.street(cx, cz) > kFenceFrom - 1 && j.world.get(cx, y, cz) != air) {
            j.world.set(cx, y, cz, block);
        }
    }

    // How far before the front the fence stands, at this place along it; 0 if there is no garden.
    int garden_depth(double u) const {
        for (int n = 1; n <= kFarthest; ++n) {
            const int cx = x(u, -n), cz = z(u, -n);
            if (!free(cx, cz)) {
                return 0;
            }
            if (j.field.street(cx, cz) < kFenceFrom) {
                return n - 1;
            }
        }
        return 0;
    }

    std::optional<double> garage(int count) const {
        for (const double from : {count + 1.0, -1.0 - kGarageWide}) {
            bool room = true;
            for (double u = from - 0.5; u <= from + kGarageWide + 0.5; u += 0.5) {
                for (double v = 1; v <= kGarageDeep + 2.5; v += 0.5) {
                    room = room && free(x(u, v), z(u, v)) && j.field.street(x(u, v), z(u, v)) > kFenceFrom + 1;
                }
                room = room && garden_depth(u) > 0;
            }
            const int low = ground_y(j.tile, x(from, 2), z(from, 2)), high = ground_y(j.tile, x(from + kGarageWide, 2 + kGarageDeep), z(from + kGarageWide, 2 + kGarageDeep));
            if (room && std::abs(low - high) <= 1) {
                return from;
            }
        }
        return std::nullopt;
    }

    // No room for a garage: a strip beside the house where a car can stand, from the street to behind the front wall.
    std::optional<double> strip(int count) const {
        for (const double from : {count + 0.5, -0.5 - kStripWide}) {
            bool room = true;
            for (double u = from; u <= from + kStripWide && room; u += 0.5) {
                for (double v = 0; v <= kStripDeep && room; v += 0.5) {
                    room = free(x(u, v), z(u, v)) && j.field.street(x(u, v), z(u, v)) > kFenceFrom;
                }
                room = room && garden_depth(u) > 0;
            }
            if (room) {
                return from;
            }
        }
        return std::nullopt;
    }

    void build_garage(double from) const {
        const int foot = ground_y(j.tile, x(from + kGarageWide / 2.0, 2), z(from + kGarageWide / 2.0, 2));
        const Look& l = j.look;
        const Mix wall = mix_of(j.world, l.wall);
        const BlockId door = j.id("white_concrete"), rail = j.id("light_gray_concrete"), floor = j.id("smooth_stone"), roof = j.id(l.roof), lamp = j.id("sea_lantern");
        for (int cz = z(from + 2, 5) - 9; cz <= z(from + 2, 5) + 9; ++cz) {
            for (int cx = x(from + 2, 5) - 9; cx <= x(from + 2, 5) + 9; ++cx) {
                const double u = j.axis.u(cx, cz) - from, v = j.axis.v(cx, cz) - 2;
                if (u < 0 || v < 0 || u > kGarageWide || v > kGarageDeep || !j.mine(cx, cz) || !free(cx, cz)) {
                    continue;
                }
                bool edge = false;
                for (const Dir d : all_dirs) {
                    const double nu = j.axis.u(cx + dx(d), cz + dz(d)) - from, nv = j.axis.v(cx + dx(d), cz + dz(d)) - 2;
                    edge = edge || nu < 0 || nv < 0 || nu > kGarageWide || nv > kGarageDeep;
                }
                const bool gate = edge && v < 1.5 && u > 1.2 && u < kGarageWide - 1.2;
                for (int y = std::min(foot, ground_y(j.tile, cx, cz)); y <= foot; ++y) {
                    j.world.set(cx, y, cz, floor);
                }
                for (int h = 1; h <= kGarageHigh; ++h) {
                    j.world.set(cx, foot + h, cz, gate ? (h == 2 ? rail : door) : edge ? wall.at(cx, foot + h, cz) : air);
                }
                j.world.set(cx, foot + kGarageHigh + 1, cz, !edge && std::abs(u - kGarageWide / 2.0) < 0.8 && std::abs(v - kGarageDeep / 2.0) < 0.8 ? lamp : roof);
            }
        }
    }
};

}  // namespace

void build_yard(Job& j, const std::function<bool(int, int)>& sure) {
    const Look& l = j.look;
    const bool house = l.style == Style::weatherboard || l.style == Style::brick_house, terrace = l.style == Style::terrace;
    if (j.door < 0 || j.front < 0 || j.lowest > 0 || (!house && !terrace) || l.shops) {
        return;
    }
    const Garden g{j, sure};
    const int count = j.shape.faces[static_cast<std::size_t>(j.front)].count;
    const WallSpot& door = j.shape.walls[static_cast<std::size_t>(j.door)];
    const double door_u = j.axis.u(door.x, door.z);
    const std::optional<double> garage = house && j.shape.area > 60 ? g.garage(count) : std::nullopt;
    if (garage) {
        g.build_garage(*garage);
    }
    const std::optional<double> strip = house && !garage ? g.strip(count) : std::nullopt;
    const BlockId path = j.id(j.seed % 3 == 0 ? "bricks" : "smooth_stone"), drive = j.id(j.seed % 5 < 3 ? "light_gray_concrete" : "polished_andesite");
    for (int n = 1; n <= g.garden_depth(door_u) + 1; ++n) {
        g.pave(g.x(door_u, -n), g.z(door_u, -n), path);
    }
    if (garage) {
        for (double u = *garage + 1; u < *garage + kGarageWide - 0.5; u += 0.5) {
            for (double v = 1.75; v >= -g.garden_depth(u) - 1; v -= 0.5) {
                g.pave(g.x(u, v), g.z(u, v), drive);
            }
        }
    }
    if (strip) {
        for (double u = *strip; u <= *strip + kStripWide; u += 0.5) {
            for (double v = kStripDeep; v >= -g.garden_depth(u) - 1; v -= 0.5) {
                g.pave(g.x(u, v), g.z(u, v), drive);
            }
        }
    }
    // Shrubs under the front windows, and here and there one in the grass.
    if (house) {
        static constexpr std::array<std::string_view, 3> kShrubs{"azalea", "flowering_azalea", "oak_leaves[distance=1,persistent=true,waterlogged=false]"};
        const BlockId shrub = j.id(kShrubs[j.seed / 11 % kShrubs.size()]);
        for (int u = 0; u < count; ++u) {
            const int depth = g.garden_depth(u);
            if (depth < 4 || std::abs(u - door_u) < 2.5) {
                continue;
            }
            for (int n = 1; n < depth - 1; ++n) {
                const int cx = g.x(u, -n), cz = g.z(u, -n);
                if (hash_at(j.seed, cx, 1, cz) % (n == 1 ? 2 : 23) == 0) {
                    g.stand(cx, cz, 1, shrub);
                }
            }
        }
    }
    // Pickets, low brick, a hedge or nothing; iron before terraces.
    static constexpr std::array<std::string_view, 5> kFences{"birch_fence", "brick_wall", "pale_oak_fence", "stone_brick_wall", "oak_leaves[distance=1,persistent=true,waterlogged=false]"};
    const std::uint64_t taste = j.seed / 7 % 7;
    if (!terrace && taste >= kFences.size()) {
        return;
    }
    const BlockId fence = j.id(terrace ? "iron_bars" : kFences[taste]);
    std::optional<std::pair<int, int>> last;
    for (double u = terrace ? 0 : -2.5; u <= count + (terrace ? 0 : 2.5); u += 0.5) {
        const int depth = g.garden_depth(u);
        const bool open = std::abs(u - door_u) < 1.3 || (garage && u > *garage && u < *garage + kGarageWide) || (strip && u > *strip - 0.5 && u < *strip + kStripWide + 0.5);
        if (depth < 2 || open) {
            last.reset();
            continue;
        }
        const std::pair here{g.x(u, -depth), g.z(u, -depth)};
        if (last && last->first != here.first && last->second != here.second) {
            g.stand(last->first, here.second, 1, fence);  // fences only join straight on
        }
        g.stand(here.first, here.second, 1, fence);
        last = here;
    }
}

}  // namespace real::built

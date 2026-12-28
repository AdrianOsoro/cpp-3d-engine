// Flinders Street Station (Fawcett and Ashworth, 1910). Outline and heights of all its parts are measured; by hand come the
// ochre and cream of the front, the dome over the corner with the arch and the row of clocks under it, the pavilions, the
// clock tower at Elizabeth Street and the open roofs over the platforms.
#include <cmath>

#include "real/landmarks/landmarks.hpp"
#include "real/landmarks/pieces.hpp"

namespace real::built {

namespace {

// Where it lies in the world; its parts carry no name in the map.
constexpr double kWest = -270, kEast = 80, kNorth = -40, kSouth = 200;
constexpr Point kDome{-2, -1}, kClockTower{-222, 103};
constexpr double kAlongX = 0.88, kAlongZ = -0.47;  // Flinders Street
constexpr const char *kGreen = "waxed_oxidized_copper", *kGreenRib = "waxed_oxidized_cut_copper";

double away(const Job& j, Point p) {
    const double x = j.shape.x0 + j.shape.w / 2.0, z = j.shape.z0 + j.shape.d / 2.0;
    return std::hypot(x - p.x, z - p.z);
}

}  // namespace

bool is_flinders(const Building& b) {
    if (b.sort != "train_station" || !(b.name.empty() || b.name == "Flinders Street Station") || !b.part) {
        return false;
    }
    const Metres p = b.outline.outer.front();
    return p.x > kWest && p.x < kEast && p.z > kNorth && p.z < kSouth;
}

void dress_flinders(Job& j) {
    Look& l = j.look;
    l = Look{};
    l.style = Style::station;
    l.wall = {{"yellow_terracotta", 6}, {"honeycomb_block", 1}};
    l.trim = "smooth_sandstone", l.trim_family = "smooth_sandstone", l.plinth = "bricks";
    l.glass = "light_blue_stained_glass";
    l.windows = Windows::arched, l.bay = 6, l.wide = 3;
    l.storey = 5.5, l.ground = 6;
    l.partition = "smooth_sandstone", l.wood = "dark_oak", l.floor = "polished_diorite", l.roof = "red_terracotta", l.roof_slab = "brick_slab";
    l.use_ground = Use::station, l.use_upper = Use::office;
    l.cornice = l.pilasters = l.bands = true;
    if (j.lowest == 0) {
        l.open_sides = l.shops = l.veranda = true, l.parapet = l.pilasters = false;
        l.roof = "light_gray_concrete";
    } else if (j.lowest < 10) {
        l.open_sides = true, l.pilasters = l.parapet = false, l.roof = "light_gray_concrete", l.use_upper = Use::empty;
    } else if (j.lowest > 20) {
        l.bay = 4, l.wide = 2, l.use_upper = Use::empty;
        l.roof_kind = j.b.roof == RoofKind::pyramidal ? RoofKind::pyramidal : RoofKind::hipped;
        l.parapet = l.pilasters = false, l.storey = 100;
        l.roof = kGreen, l.roof_slab = "waxed_oxidized_cut_copper_slab";
    }
}

// The dome's own part is built here from its roof up; what lies under it stands already.
bool build_flinders_dome(Job& j) {
    if (j.lowest < 20 || away(j, kDome) > 4) {
        return false;
    }
    World& w = j.world;
    const int roof = j.base + j.lowest, top = j.base + j.high;
    constexpr double kRadius = 7.6;
    constexpr int kDrum = 6, kLantern = 4;
    const int spring = roof - 1 + kDrum;
    drum(w, kDome, kRadius, roof - 1, kDrum, "yellow_terracotta", "smooth_sandstone", "light_blue_stained_glass", 12);
    dome(w, kDome, kRadius - 0.4, spring, top - kLantern - spring, kGreen, kGreenRib, 8);
    each_column(w, kDome, 2, [&](int x, int z) {
        const double r = std::hypot(x + 0.5 - kDome.x, z + 0.5 - kDome.z);
        for (int y = top - kLantern; y < top && r < 1.6; ++y) {
            w.set(x, y, z, w.id("smooth_sandstone"));
        }
        if (r < 0.9) {
            w.set(x, top, z, w.id(kGreen));
        }
    });
    rod(w, kDome, top, 4);

    // The corner below: people meet under the clocks. It looks out between the two streets.
    const double nx = kAlongX + kAlongZ, nz = kAlongZ - kAlongX, length = std::hypot(nx, nz), fx = nx / length, fz = nz / length;
    const BlockId ochre = w.id("yellow_terracotta"), cream = w.id("smooth_sandstone"), white = w.id("white_concrete"), glass = w.id("yellow_stained_glass"), glow = w.id("ochre_froglight[axis=y]"), board_wood = w.id("dark_oak_planks");
    constexpr int kDoorHigh = 6, kClocks = 8, kFan = 11;
    constexpr double kHalf = 7;
    each_column(w, kDome, 16, [&](int x, int z) {
        const double px = x + 0.5 - kDome.x, pz = z + 0.5 - kDome.z, ahead = px * fx + pz * fz, side = -px * fz + pz * fx, off = std::abs(side);
        if (ahead < 1 || off > kHalf + 2) {
            return;
        }
        const bool outside = j.field.owner(x, z) == -1;
        bool wall = false;
        for (const Dir d : all_dirs) {
            wall = wall || (j.field.owner(x + dx(d), z + dz(d)) == -1) != outside;
        }
        if (outside) {
            // Nothing the plain walls put before them may stand in front of the arch and the clocks.
            for (int h = 1; h < j.lowest - 1 && wall; ++h) {
                w.set(x, j.base + h, z, air);
            }
            return;
        }
        if (!wall) {
            for (int h = 1; h < kDoorHigh && off < kHalf; ++h) {
                w.set(x, j.base + h, z, air);
            }
            // A bright wall right behind the coloured window, so that it glows and no floor shows through.
            bool behind = false;
            for (int a = -1; a <= 1; ++a) {
                for (int b = -1; b <= 1; ++b) {
                    behind = behind || j.field.owner(x + 2 * a, z + 2 * b) == -1;
                }
            }
            for (int h = kFan; h <= kFan + kHalf && behind; ++h) {
                if (std::hypot(side, h - kFan) <= kHalf + 1) {
                    w.set(x, j.base + h, z, glow);
                }
            }
            return;
        }
        const int place = static_cast<int>(std::lround(side));
        for (int h = 1; h < j.lowest; ++h) {
            BlockId what = h % 6 == 0 ? cream : ochre;
            if (h < kDoorHigh) {
                what = std::abs(place) % 4 == 2 || off > kHalf ? cream : air;
            } else if (h < kFan) {
                // A row of small faces on a dark board, one on every second block along the street.
                const bool turn_of_a_clock = (x & 1) == 0;
                const bool board = std::abs(h - kClocks) <= 1 && std::abs(place) <= 6, clock = h == kClocks && turn_of_a_clock && std::abs(place) <= 5;
                what = !board ? cream : clock ? white : board_wood;
                for (const Dir d : all_dirs) {
                    if (board && clock && j.field.owner(x + dx(d), z + dz(d)) == -1) {
                        w.set(x + dx(d), j.base + h, z + dz(d), w.id("polished_blackstone_button[face=wall,facing=" + std::string(name_of(d)) + ",powered=false]"));  // the hands
                    }
                }
            } else {
                const double r = std::hypot(side, h - kFan);
                const bool bar = h == kFan || std::abs(place) == 3;
                what = r > kHalf + 1.4 ? what : r > kHalf - 0.4 || bar ? cream : glass;
            }
            w.set(x, j.base + h, z, what);
        }
    });
    // No lawn at the foot of the station: the paving of the footpath comes up to the wall.
    const BlockId grass = w.id("grass_block[snowy=false]");
    constexpr double kFront = 34;
    each_column(w, kDome, kFront, [&](int x, int z) {
        const int y = ground_y(j.tile, x, z);
        if (j.field.owner(x, z) != -1 || !w.inside(x, y, z) || w.get(x, y, z) != grass) {
            return;
        }
        constexpr int kSpread = 9;
        for (int n = 1; n <= kSpread; ++n) {
            for (const Dir d : all_dirs) {
                const int to_x = x + n * dx(d), to_z = z + n * dz(d), to_y = ground_y(j.tile, to_x, to_z);
                const BlockId there = w.inside(to_x, to_y, to_z) && j.field.owner(to_x, to_z) == -1 && j.field.street(to_x, to_z) > 0.5F ? w.get(to_x, to_y, to_z) : grass;
                if (there != grass && there != air && !w.state(there).contains("slab")) {
                    w.set(x, y, z, there);
                    w.set(x, y + 1, z, air);
                    return;
                }
            }
        }
    });
    build_flinders_hall(j);
    return true;
}

void crown_flinders(Job& j) {
    if (j.lowest <= 20 || away(j, kClockTower) > 4) {
        return;
    }
    const Turned t{kClockTower, kAlongX, kAlongZ};
    constexpr double kHalf = 3.6;
    const BlockId ochre = j.id("yellow_terracotta"), cream = j.id("smooth_sandstone");
    const int foot = j.base + j.lowest, top = j.base + j.high;
    each_column(j.world, t.c, kHalf * 1.5, [&](int x, int z) {
        const double u = std::abs(t.u(x, z)), v = std::abs(t.v(x, z));
        for (int y = foot; y <= top && std::max(u, v) <= kHalf; ++y) {
            j.world.set(x, y, z, y == top || y == foot || (u > kHalf - 1.2 && v > kHalf - 1.2) ? cream : ochre);
        }
    });
    clocks(j.world, t, kHalf, top - 3);
    dome(j.world, t.c, kHalf + 0.4, top, 4, kGreen, kGreenRib, 8);
    rod(j.world, t.c, top + 4, 3);
}

}  // namespace real::built

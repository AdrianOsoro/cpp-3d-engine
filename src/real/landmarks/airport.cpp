// Melbourne Airport: the glass terminals and the two control towers. The map has the outlines, and of the towers only the
// cabins. The new tower is 75 m high, the old one of the sixties 47 m (airwaysmuseum.com and Airservices, as quoted there).
#include <cmath>

#include "real/landmarks/towns.hpp"

namespace real::built {

namespace {

struct Tower {
    std::string_view name;
    int high;
    double shaft, cabin;  // half widths
};
constexpr Tower kTowers[]{{"Melbourne Airport Control Tower", 75, 3.6, 6.5}, {"Old Melbourne Airport Control Tower", 47, 3, 5.5}};

void build_tower(Job& j, const Tower& tower) {
    World& w = j.world;
    const Frame f = frame_of(j.b.outline);
    const Turned t{{f.cx, f.cz}, f.ux, f.uz};
    const int cabin = tower.high - 9, floor = cabin - 1;  // the room of the controllers and the storey under it
    constexpr int kGlass = 4, kFlare = 5;
    const BlockId concrete = w.id("white_concrete"), line = w.id("light_gray_concrete"), glass = w.id("cyan_stained_glass"), dark = w.id("gray_concrete"), lamp = w.id("sea_lantern"), base = w.id("stone_bricks"), red = w.id("red_concrete");
    each_column(w, t.c, tower.cabin * 1.5 + 2, [&](int x, int z) {
        const double u = std::abs(t.u(x, z)), v = std::abs(t.v(x, z)), off = std::max({u, v, (u + v) * 0.7071});
        const int ground = ground_y(j.tile, x, z);
        if (off <= tower.shaft) {
            for (int y = ground; y <= j.base; ++y) {
                w.set(x, y, z, base);
            }
        }
        for (int h = 1; h <= tower.high - 2; ++h) {
            const double flare = h > floor - kFlare ? (h - floor + kFlare) * (tower.cabin - tower.shaft) / kFlare : 0;
            const double wide = h >= floor ? tower.cabin + (h >= cabin + kGlass ? 0.7 : 0) : tower.shaft + std::max(0.0, flare);
            if (off > wide) {
                continue;
            }
            const bool shell = off > wide - 1.1, slit = std::min(u, v) < 0.6 && h % 8 > 2 && h < floor - kFlare, door = h < 4 && v < 0.6 && t.u(x, z) > 0;
            BlockId block = air;
            if (h == floor || h == cabin + kGlass || h == cabin + kGlass + 1) {
                block = h == floor ? concrete : off < 1.5 && h == cabin + kGlass ? lamp : dark;
            } else if (h > cabin + kGlass) {
                block = off < 2.2 ? line : air;
            } else if (h > floor) {
                block = shell ? glass : air;
            } else if (shell) {
                block = door ? air : slit ? glass : h % 12 == 0 ? line : concrete;
            }
            w.set(x, j.base + h, z, block);
        }
    });
    rod(w, t.c, j.base + tower.high - 5, 5);
    for (const double side : {-1.0, 1.0}) {
        const int x = static_cast<int>(std::floor(t.c.x + side * 3 * t.ux)), z = static_cast<int>(std::floor(t.c.z + side * 3 * t.uz));
        w.set(x, j.base + cabin + kGlass + 2, z, red);  // the lights that warn aircraft
    }
}

// Skylights and ribs across the wide white roofs, and the rooms for machines.
void roof_details(Job& j) {
    const Frame f = frame_of(j.b.outline);
    const Turned t{{f.cx, f.cz}, f.ux, f.uz};
    constexpr int kRib = 12, kEdge = 5, kLight = 3;
    const BlockId rib = j.id("light_gray_concrete"), glass = j.id("light_blue_stained_glass"), box = j.id("gray_concrete");
    const auto wrap = [](double n, int by) { return ((static_cast<int>(std::floor(n)) % by) + by) % by; };
    each_column(j.world, t.c, f.half_u + f.half_v, [&](int x, int z) {
        if (!j.shape.inner(x, z) || j.field.owner(x, z) != j.index) {
            return;
        }
        const double u = t.u(x, z), v = t.v(x, z);
        const int deep = j.shape.deep(x, z), a = wrap(u, kRib), b = wrap(v, kRib * 2), y = j.base + j.deck();
        if (a == 0) {
            j.world.set(x, y, z, rib);
        } else if (deep > kEdge && std::abs(a - kRib / 2) < kLight && b > 3 && b < 20) {
            j.world.set(x, y, z, glass);
        } else if (deep > kEdge && b < 3 && hash_at(j.seed, static_cast<int>(std::floor(u / kRib)), 1, static_cast<int>(std::floor(v / (kRib * 2)))) % 3 == 0 && a > 2 && a < 10) {
            j.world.set(x, y + 1, z, box), j.world.set(x, y + 2, z, box);
        }
    });
}

bool is_terminal(const Job& j) {
    const Frame f = frame_of(j.b.outline);
    constexpr Point kMiddle{-12700, -14750};
    constexpr double kAirport = 900;
    if (std::hypot(f.cx - kMiddle.x, f.cz - kMiddle.z) > kAirport) {
        return false;
    }
    const std::string_view name = j.b.name;
    // The piers with the gates carry no name.
    return name.starts_with("T1 ") || name.starts_with("T2 ") || name.starts_with("T3 ") || name.starts_with("T4") || j.b.id == 1249004521 || j.b.id == 1249013157;
}

}  // namespace

bool build_airport(Job& j) {
    for (const Tower& tower : kTowers) {
        if (j.b.name == tower.name) {
            build_tower(j, tower);
            return true;
        }
    }
    return false;
}

void dress_airport(Job& j) {
    if (!is_terminal(j)) {
        return;
    }
    Look& l = j.look;
    l = Look{};
    l.style = Style::civic;
    l.windows = Windows::curtain, l.bay = 6, l.wide = 5;
    l.glass = j.b.name.starts_with("T4") ? "gray_stained_glass" : "light_blue_stained_glass";
    l.wall = {{"white_concrete", 1}}, l.trim = "white_concrete", l.mullion = "light_gray_concrete", l.spandrel = "white_concrete";
    l.roof = "white_concrete", l.floor = "polished_diorite", l.storey = 5, l.ground = 6;
    l.bands = true, l.use_ground = l.use_upper = Use::lobby;
}

void crown_airport(Job& j) {
    if (is_terminal(j)) {
        roof_details(j);
    }
}

}  // namespace real::built

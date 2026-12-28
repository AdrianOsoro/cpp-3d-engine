// Geelong's waterfront: the glass pavilion with the steam carousel of 1892 and the white hall at the end of Cunningham Pier.
// Outlines are the map's. The carousel has 36 horses and two chariots (greatoceanroadaustralia.org); how high the pavilion is and
// how the horses are painted is judged by eye.
#include <array>
#include <cmath>
#include <numbers>

#include "real/landmarks/towns.hpp"

namespace real::built {

namespace {

constexpr double kTurn = 2 * std::numbers::pi;

// A round platform with three rings of galloping horses round an engine, under a striped tent.
void carousel(World& w, Point c, int floor) {
    constexpr double kPlatform = 7.4, kEngine = 1.7;
    constexpr int kRound = 12, kTent = 5;  // horses in a ring; the height of the tent's edge
    constexpr std::array kRings{3.3, 4.9, 6.5};
    static constexpr std::array<std::string_view, 5> kCoats{"smooth_quartz", "birch", "dark_oak", "smooth_sandstone", "polished_granite"};
    const BlockId deck = w.id("oak_planks"), rim = w.id("red_concrete"), gold = w.id("gold_block"), mirror = w.id("light_blue_stained_glass"), red = w.id("red_wool"), cream = w.id("yellow_wool"),
                  lamp = w.id("sea_lantern"), pole = w.id("end_rod[facing=up]");
    each_column(w, c, kPlatform + 2, [&](int x, int z) {
        const double ax = x + 0.5 - c.x, az = z + 0.5 - c.z, r = std::hypot(ax, az), turn = std::atan2(az, ax) / kTurn + 1;
        if (r > kPlatform + 0.8) {
            return;
        }
        if (r <= kPlatform) {
            w.set(x, floor + 1, z, r > kPlatform - 1 ? rim : deck);
        }
        const bool stripe = static_cast<int>(turn * 16) % 2 == 0;
        const int roof = floor + 1 + kTent + static_cast<int>((kPlatform + 0.8 - r) * 0.45);
        w.set(x, roof, z, stripe ? red : cream);
        if (r > kPlatform - 0.3) {
            w.set(x, roof - 1, z, static_cast<int>(turn * 32) % 4 == 0 ? lamp : gold);
        }
        if (r <= kEngine) {
            for (int y = floor + 2; y < roof; ++y) {
                w.set(x, y, z, y == floor + 2 || y == roof - 1 ? gold : mirror);
            }
        }
    });
    for (std::size_t ring = 0; ring < kRings.size(); ++ring) {
        for (int n = 0; n < kRound; ++n) {
            const double angle = kTurn * (n + 0.33 * static_cast<double>(ring)) / kRound;
            const int x = static_cast<int>(std::floor(c.x + std::cos(angle) * kRings[ring])), z = static_cast<int>(std::floor(c.z + std::sin(angle) * kRings[ring]));
            // They run clockwise as seen from above, so that riders have their outer side to the crowd.
            const double ahead_x = -std::sin(angle), ahead_z = std::cos(angle);
            const Dir ahead = std::abs(ahead_x) > std::abs(ahead_z) ? (ahead_x > 0 ? Dir::east : Dir::west) : (ahead_z > 0 ? Dir::south : Dir::north);
            const int up = floor + 2 + (n % 2);
            if (up > floor + 2) {
                w.set(x, floor + 2, z, pole);
            }
            const bool chariot = ring == 0 && n % 6 == 0;
            w.set(x, up, z, w.id(stair(std::string(chariot ? "crimson" : kCoats[static_cast<std::size_t>(n * 3 + static_cast<int>(ring)) % kCoats.size()]), ahead)));
            for (int y = up + 1; y <= floor + kTent; ++y) {
                w.set_if_air(x, y, z, pole);
            }
        }
    }
}

}  // namespace

bool build_geelong_carousel(Job& j) {
    if (j.b.name != "The Carousel") {
        return false;
    }
    constexpr int kEaves = 7;
    constexpr double kBow = 3;  // how much higher the roof is along its middle
    constexpr int kBay = 5;
    World& w = j.world;
    const Frame f = frame_of(j.b.outline);
    const Turned t{{f.cx, f.cz}, f.ux, f.uz};
    const BlockId floor = w.id("polished_andesite"), base = w.id("stone_bricks"), steel = w.id("white_concrete"), glass = w.id("light_blue_stained_glass"), roof = w.id("light_gray_concrete"), rib = w.id("white_concrete"), lamp = w.id("sea_lantern");
    each_column(w, t.c, f.half_u + f.half_v + 2, [&](int x, int z) {
        const double u = t.u(x, z), v = t.v(x, z), in_u = f.half_u - std::abs(u), in_v = f.half_v - std::abs(v), in = std::min(in_u, in_v);
        const int top = j.base + kEaves + static_cast<int>(std::lround(kBow * (1 - (v / f.half_v) * (v / f.half_v))));
        if (in < -1.5) {
            return;
        }
        if (in < 0) {
            w.set(x, top, z, rib);  // the roof stands out over the glass
            return;
        }
        for (int y = ground_y(j.tile, x, z); y < j.base; ++y) {
            w.set(x, y, z, base);
        }
        w.set(x, j.base, z, floor);
        const double along = in_u < in_v ? v : u;
        const int place = static_cast<int>(std::floor(std::abs(along))) % kBay;
        const bool shell = in < 1, post = shell && (place == 0 || (in_u < 1.5 && in_v < 1.5)), door = shell && in_u < in_v && std::abs(v) < 2;
        for (int y = j.base + 1; y < top; ++y) {
            const int h = y - j.base;
            w.set(x, y, z, !shell || (door && h < 4) ? air : post || h == 4 ? steel : glass);
        }
        const bool beam = static_cast<int>(std::floor(std::abs(u))) % kBay == 0;
        w.set(x, top, z, shell ? rib : roof);
        if (!shell && beam && static_cast<int>(std::floor(std::abs(v))) % 6 == 3) {
            w.set(x, top - 1, z, lamp);
        }
    });
    carousel(w, {t.c.x, t.c.z}, j.base);
    return true;
}

void dress_geelong(Job& j) {
    // The hall at the pier's end has no name in the map; its place on the pier tells.
    constexpr Point kHall{-47439, 43022};
    const Frame f = frame_of(j.b.outline);
    if (std::hypot(f.cx - kHall.x, f.cz - kHall.z) > 6 || j.shape.area < 1500) {
        return;
    }
    Look& l = j.look;
    l = Look{};
    l.style = Style::weatherboard;
    l.wall = {{"white_concrete", 1}}, l.trim = "white_concrete", l.trim_family = "smooth_quartz", l.plinth = "spruce_planks";
    l.windows = Windows::wide, l.bay = 5, l.wide = 3, l.glass = "light_blue_stained_glass";
    l.storey = l.ground = 4;
    l.roof_kind = RoofKind::hipped, l.parapet = false, l.roof = "light_gray_concrete", l.roof_slab = "light_gray_concrete_slab";
    l.floor = "oak_planks", l.use_ground = l.use_upper = Use::lobby;
}

}  // namespace real::built

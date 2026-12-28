// The west: Southern Cross Station under its roof of white dunes, and the big wheel beyond the harbour.
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "core/noise.hpp"
#include "melbourne/quarters.hpp"
#include "metro/rooms.hpp"
#include "metro/tower.hpp"

namespace melbourne {

namespace {

using metro::Kit;
using metro::RoomKind;

constexpr Block kStation{46, 113, 75, 279};
constexpr int kHeads = 250;       // here the tracks end; south of it lies the hall towards Collins Street
constexpr int kHallWest = 65;     // and east of it the long hall beside Spencer Street
constexpr double kDune = 23.86;   // from one crest of the roof to the next

// The roof rises to a round crest over every bay and sags to a crease between, and it leans up towards the street.
double roof_at(int x, int z) {
    const double s = (x - kStation.x0) / static_cast<double>(kStation.width() - 1), t = (z - kStation.z0) / kDune;
    const double crest = std::abs(std::sin(t * std::numbers::pi));
    return 11 + 5.5 * std::sqrt(crest) * (0.75 + 0.25 * std::sin(s * std::numbers::pi)) + 2.5 * s;
}

void station_roof(const Town& t) {
    const BlockId white = t.id("white_concrete"), quartz = t.id("smooth_quartz"), glass = t.id("white_stained_glass"), steel = t.id("light_gray_concrete");
    for (int z = kStation.z0; z <= kStation.z1; ++z) {
        const double bay = std::fmod((z - kStation.z0) / kDune, 1.0);
        for (int x = kStation.x0 - 1; x <= kStation.x1; ++x) {
            const int h = static_cast<int>(std::lround(roof_at(x, z)));
            // Next to a steep place the roof is thicker, so no gap opens in it.
            const int lowest = std::min({h, static_cast<int>(std::lround(roof_at(x, z + 1))) + 1, static_cast<int>(std::lround(roof_at(x, z - 1))) + 1});
            const bool light = std::abs(bay - 0.5) < 0.07 && x % 6 != 0;
            t.box(x, std::min(lowest, h), z, x, h, z, light ? glass : x % 6 == 0 ? steel : (x + z) % 7 == 0 ? quartz : white);
            if (x % 6 == 3 && std::abs(bay - 0.25) < 0.021) {
                t.set(x, std::min(lowest, h) - 1, z, "sea_lantern");
            }
        }
    }
    // Columns stand in the creases and fork below the roof.
    for (int n = 0; n <= 7; ++n) {
        const int z = std::clamp(kStation.z0 + static_cast<int>(std::lround(n * kDune)), kStation.z0 + 1, kStation.z1 - 1);
        for (const int x : {47, 56, 65, 74}) {
            const int top = static_cast<int>(std::lround(roof_at(x, z))) - 1;
            for (int h = 1; h <= top; ++h) {
                t.set(x, h, z, "light_gray_concrete");
            }
            for (int i = 1; i <= 3; ++i) {
                for (const int side : {-1, 1}) {
                    const int bz = z + side * i, h = top - 3 + i;
                    if (bz > kStation.z0 && bz < kStation.z1) {
                        t.fill(x, h, bz, "light_gray_concrete");
                    }
                }
            }
        }
    }
}

void station_inside(const Town& t) {
    const auto& s = kStation;
    const Mix floor = t.world().mix({{"polished_diorite", 5}, {"smooth_stone", 2}, {"light_gray_concrete", 2}});
    t.clear(s.x0, 1, s.z0, s.x1, 24, s.z1);
    t.box(s.x0, 0, s.z0, s.x1, 0, s.z1, floor);
    // Three platforms, two tracks between each pair; from the hall one walks straight onto them, up one step.
    for (int z = s.z0; z < kHeads; ++z) {
        for (int x = s.x0; x < kHallWest; ++x) {
            const int across = (x - s.x0) % 8;  // 0 to 3 platform, 4 to 7 track
            const bool platform = across < 4 || x > 61;
            if (platform) {
                t.set(x, 1, z, across == 0 || across == 3 ? "yellow_concrete" : "smooth_stone");
                if (across == 0 && x == s.x0) {
                    t.set(x, 1, z, "smooth_stone");
                }
            } else {
                t.set(x, 0, z, "andesite");
                if (across == 5 || across == 6) {
                    t.set(x, 0, z, z % 2 == 0 ? "spruce_planks" : "andesite");
                }
                if (across == 5) {
                    t.set(x, 1, z, "rail[shape=north_south,waterlogged=false]");
                }
            }
            if (platform && across == 1 && z % 12 == 4) {
                t.set(x, 2, z, stair("spruce", Dir::west));
                t.set(x, 2, z + 1, stair("spruce", Dir::west));
            }
        }
    }
    for (int x = s.x0; x < kHallWest; ++x) {
        const int across = (x - s.x0) % 8;
        if (across >= 4 && x <= 61) {
            t.set(x, 1, kHeads - 1, "red_concrete");  // buffers
            t.set(x, 1, kHeads, "iron_bars");
        } else {
            t.set(x, 1, kHeads, stair("smooth_quartz", Dir::north));
        }
    }
    // A train waits at the second platform: white, with a blue band and yellow doors.
    for (int z = 150; z <= 236; ++z) {
        const bool joint = (z - 150) % 29 == 28, door = (z - 150) % 29 % 7 == 3;
        for (int x = 58; x <= 61; ++x) {
            const bool side = x == 58 || x == 61, end = z == 150 || z == 236;
            t.set(x, 1, z, "gray_concrete");
            for (int h = 2; h <= 4; ++h) {
                t.set(x, h, z, joint ? "gray_concrete" : end && h == 3 ? "black_stained_glass" : side && door ? "yellow_concrete" : side || end ? (h == 3 ? "gray_stained_glass" : h == 2 ? "blue_concrete" : "white_concrete") : "air");
            }
            t.set(x, 5, z, joint ? "gray_concrete" : "light_gray_concrete");
        }
    }
    // A wall of glass towards Spencer Street with a way in every bay, and little shops along the hall.
    for (int z = s.z0; z <= s.z1; ++z) {
        const int top = static_cast<int>(std::lround(roof_at(s.x1, z)));
        const bool way = z % 24 >= 10 && z % 24 <= 13;
        for (int h = 1; h < top; ++h) {
            t.fill(s.x1, h, z, way && h <= 4 ? "air" : h == 5 || z % 6 == 0 ? "white_concrete" : "light_blue_stained_glass");
        }
        t.fill(kHallWest, 2, z, z < kHeads && z % 10 > 3 ? "glass_pane" : "air");
    }
    for (int x = s.x0; x <= s.x1; ++x) {
        for (const int z : {s.z0, s.z1}) {
            const bool way = z == s.z1 && x % 10 >= 4 && x % 10 <= 6;
            for (int h = 1; h < static_cast<int>(std::lround(roof_at(x, z))); ++h) {
                t.fill(x, h, z, way && h <= 4 ? "air" : h == 5 || x % 6 == 0 ? "white_concrete" : "light_blue_stained_glass");
            }
        }
    }
    static constexpr std::array kKinds{RoomKind::cafe, RoomKind::bakery, RoomKind::books, RoomKind::florist};
    for (int n = 0; n < 4; ++n) {
        // Kiosks: a room of glass seven wide, open towards the hall.
        const int z = 124 + n * 32;
        const Kit k = t.kit({66, z, 71, z + 8}, Dir::east);
        k.ring(0, 1, 0, k.width() - 1, 4, k.depth() - 1, "glass");
        k.box(0, 5, 0, k.width() - 1, 5, k.depth() - 1, "white_concrete");
        k.box(0, 4, 0, k.width() - 1, 4, 0, std::string(metro::colour_of(kKinds[static_cast<std::size_t>(n)])) + "_concrete");
        k.clear(4, 1, 0, 4, 3, 0);
        k.put(4, 5, 2, "sea_lantern");
        metro::fit_room(k.part(1, 1, k.width() - 2, k.depth() - 2), kKinds[static_cast<std::size_t>(n)], 3, 0x5c0 + static_cast<std::uint64_t>(n));
        t.spot("station kiosk", 72, 0, z + 4);
    }
    // Boards with the next trains over the heads of the platforms.
    for (int x = 48; x <= 62; x += 7) {
        t.box(x, 6, kHeads + 1, x + 4, 8, kHeads + 1, "black_concrete");
        t.box(x, 7, kHeads + 2, x + 3, 7, kHeads + 2, "black_concrete");
        t.box(x + 2, 9, kHeads + 1, x + 2, static_cast<int>(roof_at(x + 2, kHeads + 1)) - 1, kHeads + 1, "iron_chain[axis=y]");
        t.set(x, 8, kHeads + 1, "yellow_concrete");
    }
    t.spot("Southern Cross hall", 60, 0, 262);
    t.spot("Southern Cross platform", 55, 1, 200);
    t.spot("Southern Cross platform", 47, 1, 130);
}

void wheel(const Town& t) {
    constexpr int kX = 22, kZ = 32, kAxle = 25;
    constexpr double kRadius = 21;
    t.box(kX - 12, 0, kZ - 7, kX + 12, 0, kZ + 7, t.bluestone);
    const auto dot = [&](double x, double h, int z, std::string_view what) { t.set(static_cast<int>(std::lround(x)), static_cast<int>(std::lround(h)), z, what); };
    // Two rims joined by the cabins, with spokes like a seven-pointed star.
    for (const int z : {kZ - 1, kZ + 1}) {
        for (int n = 0; n < 720; ++n) {
            const double a = n * std::numbers::pi / 360;
            dot(kX + std::cos(a) * kRadius, kAxle + std::sin(a) * kRadius, z, "white_concrete");
        }
        for (int n = 0; n < 7; ++n) {
            const double a = n * 2 * std::numbers::pi / 7 + std::numbers::pi / 2, b = a + 3 * 2 * std::numbers::pi / 7;
            for (int s = 0; s <= 90; ++s) {
                dot(kX + kRadius * lerp(std::cos(a), std::cos(b), s / 90.0), kAxle + kRadius * lerp(std::sin(a), std::sin(b), s / 90.0), z, "light_gray_concrete");
            }
        }
    }
    for (int n = 0; n < 21; ++n) {
        const double a = (n + 0.5) * 2 * std::numbers::pi / 21;
        const int x = kX + static_cast<int>(std::lround(std::cos(a) * kRadius)), h = kAxle + static_cast<int>(std::lround(std::sin(a) * kRadius));
        t.set(x, h, kZ, "white_concrete");
        t.set(x, h, kZ + 2, "sea_lantern");
        if (h > 5) {
            t.box(x, h - 2, kZ, x, h - 1, kZ, "light_blue_stained_glass");
        }
    }
    // Four legs lean together at the axle.
    for (const int side : {-1, 1}) {
        for (const int foot : {-9, 9}) {
            for (int h = 0; h <= kAxle; ++h) {
                const double s = static_cast<double>(h) / kAxle;
                const int x = kX + static_cast<int>(std::lround(foot * (1 - s))), z = kZ + side * static_cast<int>(std::lround(lerp(6, 3, s)));
                t.set(x, h, z, "white_concrete");
                t.set(x + 1, h, z, "white_concrete");
            }
        }
    }
    t.box(kX - 1, kAxle - 1, kZ - 3, kX + 1, kAxle + 1, kZ + 3, "smooth_quartz");
    // The landing under the lowest cabin.
    t.box(kX - 5, 1, kZ - 1, kX + 5, 1, kZ + 1, "smooth_quartz");
    t.box(kX - 5, 1, kZ + 2, kX + 5, 1, kZ + 2, stair("smooth_quartz", Dir::north));
    t.spot("wheel landing", kX - 4, 1, kZ);
}

metro::TowerLook flats_look(const Town& t, int n) {
    if (n % 2 == 0) {
        return {Mix(t.id("white_concrete")), "white_concrete", "light_blue_stained_glass", "light_gray_concrete", "cyan_terracotta", "smooth_quartz", "smooth_quartz", "smooth_quartz", "glass_pane", "birch_planks", metro::Facade::frame, 5, {metro::Crown::garden}, true};
    }
    return {Mix(t.id("light_gray_concrete")), "gray_concrete", "gray_stained_glass", "orange_terracotta", "gray_concrete", "polished_andesite", "polished_andesite", "polished_andesite", "glass_pane", "oak_planks", metro::Facade::ribbon, 6, {metro::Crown::parapet}, true};
}

// Boardwalk on the harbour's edge, jetties with yachts, and flats that look over the water.
void harbour(const Town& t) {
    for (int z = 74; z <= 398; ++z) {
        for (int x = 26; x <= 29; ++x) {
            if (t.empty(x, 1, z) && std::abs(z - 128) > 7 && std::abs(z - 256) > 16 && from_water(x + 0.5, z + 0.5) >= 1) {
                t.set(x, 0, z, x == 29 ? "polished_andesite" : "spruce_planks");
                if (x == 29 && z % 16 == 6) {
                    t.lamp(x, z);
                } else if (x == 28 && z % 16 == 12) {
                    t.set(x, 1, z, stair("dark_oak", Dir::east));
                }
            }
        }
    }
    constexpr int kWater = sea_level - street_level;
    for (int z = 82; z <= 380; z += 24) {
        if (std::abs(z - 128) < 14 || std::abs(z - 256) < 22) {
            continue;
        }
        // Steps from the boardwalk down to a floating jetty.
        for (int n = 0; n < 5; ++n) {
            t.clear(25 - n, -n, z, 25 - n, 3, z + 1);
            t.box(25 - n, -n - 1, z, 25 - n, -n - 1, z + 1, "spruce_planks");
            t.box(25 - n, -n, z, 25 - n, -n, z + 1, stair("spruce", Dir::east));
        }
        t.box(11, kWater + 1, z, 20, kWater + 1, z + 1, slab("spruce"));
        const Kit boat = t.kit({12, z + 3, 18, z + 13}, Dir::north, kWater);
        for (int v = 0; v <= 8; ++v) {
            const int half = v == 0 ? 0 : v < 3 ? 1 : 2;
            for (int i = -half; i <= half; ++i) {
                boat.put(3 + i, 0, v, "white_concrete");
                boat.put(3 + i, 1, v, std::abs(i) == half || v == 8 ? "white_concrete" : "birch_planks");
            }
        }
        boat.box(3, 2, 3, 3, 12, 3, "stripped_birch_log[axis=y]");
        boat.box(3, 3, 4, 3, 3, 7, "white_wool");
        for (int h = 4; h <= 11; ++h) {
            boat.box(3, h, 4, 3, h, 4 + (11 - h) / 3, "white_wool");
        }
    }
    int n = 0;
    for (const Block& b : {Block{44, 371, 65, 392}, Block{70, 371, 92, 392}}) {
        metro::build_tower(t.kit({b.x0 + 1, b.z0 + 1, b.x1 - 1, b.z1 - 1}, Dir::north), {14 + n * 5, metro::Outline::notched, metro::Inside::flats, true, true, flats_look(t, n).crowns[0]}, flats_look(t, n), Rng(0xd0c + static_cast<std::uint64_t>(n)));
        ++n;
    }
    // Paved round the stadium and the flats, with gums in rows.
    for (int z = 303; z <= 408; ++z) {
        for (int x = 30; x <= 94; ++x) {
            if (t.empty(x, 1, z) && t.world().state(t.get(x, 0, z)).contains("grass_block")) {
                if (x % 12 == 6 && z % 10 == 4 && z > 362) {
                    t.plant(x, z, Plant::gum);
                } else {
                    t.set(x, 0, z, x % 8 == 0 || z % 8 == 0 ? Mix(t.id("polished_andesite")) : t.bluestone);
                }
            }
        }
    }
    t.spot("Harbour boardwalk", 27, 0, 200);
    t.spot("Harbour jetty", 15, kWater, 178);
}

}  // namespace

void build_docklands(const Town& t) {
    station_inside(t);
    station_roof(t);
    wheel(t);
    build_stadium(t);
    harbour(t);
}

}  // namespace melbourne

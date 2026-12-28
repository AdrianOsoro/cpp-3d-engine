// St Kilda's shore: Luna Park with its laughing gate and the wooden railway round it, both of 1912, the Palais Theatre
// next door and the pier. The map gives outlines; the railway's rise and fall, the wheel and the gate's drawing are free.
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "real/landmarks/landmarks.hpp"
#include "real/landmarks/pieces.hpp"
#include "real/site.hpp"

namespace real::built {

namespace {

constexpr double kTurn = 6.283185307;

struct OnRing {
    double off = std::numeric_limits<double>::max(), along = 0;  // from the line, and how far round
};
OnRing on_ring(const Line& ring, double x, double z) {
    OnRing best;
    double before = 0;
    for (std::size_t n = 0; n < ring.size(); ++n) {
        const Metres p = ring[n], q = ring[(n + 1) % ring.size()];
        const double ax = q.x - p.x, az = q.z - p.z, length = std::hypot(ax, az);
        const double t = length > 0 ? std::clamp(((x - p.x) * ax + (z - p.z) * az) / (length * length), 0.0, 1.0) : 0;
        if (const double off = std::hypot(x - p.x - t * ax, z - p.z - t * az); off < best.off) {
            best = {off, before + t * length};
        }
        before += length;
    }
    return best;
}
double round_of(const Line& ring) {
    double all = 0;
    for (std::size_t n = 0; n < ring.size(); ++n) {
        all += std::hypot(ring[(n + 1) % ring.size()].x - ring[n].x, ring[(n + 1) % ring.size()].z - ring[n].z);
    }
    return all;
}

struct Site {
    World& w;
    const Tile& tile;
    const Field& field;
    bool mine(int x, int z) const { return x >= w.x0() && z >= w.z0() && x < w.x0() + region_size && z < w.z0() + region_size; }
    bool free(int x, int z) const { return mine(x, z) && field.owner(x, z) == -1; }
    void put(int x, int y, int z, std::string_view block) const {
        if (mine(x, z)) {
            w.set(x, y, z, w.id(block));
        }
    }
};

// The gate stands on the park's short northern edge.
constexpr Point kGate{1606.5, 5312.5};
constexpr double kGateX = 0.927, kGateZ = -0.375;

void scenic_railway(const Site& s, const Area& park) {
    const Line& ring = park.outline.outer;
    const double all = round_of(ring), hills = std::max(3.0, std::round(all / 62));
    constexpr double kFrom = 1.2, kTo = 5.2;
    const OnRing at_gate = on_ring(ring, kGate.x, kGate.z);
    {
        for (int z = s.w.z0(); z < s.w.z0() + region_size; ++z) {
            for (int x = s.w.x0(); x < s.w.x0() + region_size; ++x) {
                if (std::abs(x - kGate.x) > 220 || std::abs(z - kGate.z) > 220 || !s.free(x, z) || !holds(park.outline, x + 0.5, z + 0.5)) {
                    continue;
                }
                const OnRing here = on_ring(ring, x + 0.5, z + 0.5);
                if (here.off < kFrom || here.off > kTo) {
                    continue;
                }
                const double away = std::abs(std::remainder(here.along - at_gate.along, all));
                if (away < 17) {
                    continue;  // the gate's towers take its place
                }
                const double wave = 0.5 - 0.5 * std::cos(here.along / all * hills * kTurn), rise = 5 + 8 * wave;
                const int ground = ground_y(s.tile, x, z), deck = ground_y(s.tile, 1610, 5400) + static_cast<int>(std::lround(rise));
                const bool edge = here.off < kFrom + 1 || here.off > kTo - 1;
                const bool post = edge && std::fmod(here.along, 5.0) < 1.1, tie = edge && std::fmod(here.along, 10.0) < 5;
                for (int y = ground + 1; y < deck; ++y) {
                    if (post || (tie && (y - deck) % 4 == 0)) {
                        s.put(x, y, z, "birch_fence");
                    }
                }
                s.put(x, deck, z, edge ? "birch_planks" : "spruce_planks");
                if (edge) {
                    s.put(x, deck + 1, z, "birch_fence");
                }
            }
        }
    }
}

// A round laughing face over an open mouth that is the way in, between two towers.
void laughing_gate(const Site& s) {
    const Turned t{kGate, kGateX, kGateZ};
    const int foot = ground_y(s.tile, static_cast<int>(kGate.x), static_cast<int>(kGate.z));
    constexpr double kRound = 8.4, kRays = 10.8, kMiddle = 9.5;
    each_column(s.w, kGate, 20, [&](int x, int z) {
        const double u = t.u(x, z), v = t.v(x, z);
        if (std::abs(u) > kRays || std::abs(v) > 1.6 || !s.free(x, z)) {
            return;
        }
        for (int h = 1; h < kMiddle + kRays; ++h) {
            const double up = h - kMiddle, r = std::hypot(u, up), eye = std::hypot(std::abs(u) - 3.2, up - 2.2), mouth = std::hypot(u / 4.6, (h - 1.0) / 5.6);
            std::string_view block;
            if (mouth < 1) {
                block = h == 6 || (h == 5 && std::abs(u) > 2.4) ? "white_concrete" : "";
            } else if ((mouth < 1.28 && h < 9) || std::hypot(std::abs(u) - 5.6, up + 3.6) < 1.1) {  // the corners turn up
                block = "red_concrete";
            } else if (r < kRound) {
                block = eye < 0.9 ? "black_concrete" : eye < 1.7 ? "light_blue_concrete" : eye < 2.3 ? "white_concrete" : std::abs(std::hypot(std::abs(u) - 3.2, up - 1.6) - 3.6) < 0.5 && up > 3.5 ? "brown_concrete" : std::hypot(u, up - 0.1) < 1.3 ? "orange_terracotta" : std::hypot(std::abs(u) - 5.6, up + 1.2) < 1.4 ? "pink_concrete" : "yellow_terracotta";
            } else if (r < kRays && up > -4 && std::fmod(std::atan2(up, u) + kTurn, kTurn / 18) < kTurn / 34) {
                block = "yellow_concrete";
            }
            if (!block.empty()) {
                s.put(x, foot + h, z, block);
            } else if (mouth < 1) {
                s.put(x, foot + h, z, "air");
            }
        }
        s.put(x, foot, z, "smooth_stone");
    });
    for (const double side : {-13.5, 13.5}) {
        const Point c{kGate.x + side * kGateX, kGate.z + side * kGateZ};
        const Turned tower{c, kGateX, kGateZ};
        constexpr double kHalf = 2.6;
        constexpr int kHigh = 15;
        each_column(s.w, c, 6, [&](int x, int z) {
            const double u = std::abs(tower.u(x, z)), v = std::abs(tower.v(x, z)), most = std::max(u, v);
            if (most > kHalf || !s.free(x, z)) {
                return;
            }
            const bool corner = u > kHalf - 1 && v > kHalf - 1, wall = most > kHalf - 1;
            for (int y = ground_y(s.tile, x, z); y <= foot + kHigh; ++y) {
                const int h = y - foot;
                s.put(x, y, z, h == kHigh || h == 10 || corner ? "white_concrete" : !wall ? "air" : h > 10 && h < 14 ? (std::min(u, v) < 0.8 ? "air" : "light_blue_concrete") : (h / 2) % 2 == 0 ? "red_terracotta" : "smooth_sandstone");
            }
        });
        dome(s.w, c, kHalf, foot + kHigh, 3, "waxed_oxidized_cut_copper", "white_concrete", 4);
        rod(s.w, c, foot + kHigh + 3, 3);
    }
}

// A wheel in the park's open middle.
void big_wheel(const Site& s) {
    constexpr Point kHub{1645, 5408};
    const int foot = ground_y(s.tile, static_cast<int>(kHub.x), static_cast<int>(kHub.z)), hub = foot + 12;
    constexpr double kRadius = 9;
    static constexpr std::array<std::string_view, 5> kCabins{"red_concrete", "yellow_concrete", "blue_concrete", "green_concrete", "purple_concrete"};
    const int x0 = static_cast<int>(kHub.x), z = static_cast<int>(kHub.z);
    for (int a = -11; a <= 11; ++a) {
        for (int b = -11; b <= 11; ++b) {
            const double r = std::hypot(a, b), angle = std::atan2(b, a), spoke = std::abs(std::remainder(angle, kTurn / 8)) * r;
            if (std::abs(r - kRadius) < 0.55 || r < 1 || (r < kRadius && spoke < 0.5)) {
                s.put(x0 + a, hub + b, z, "white_concrete");
            }
        }
    }
    for (int n = 0; n < 8; ++n) {
        const int a = static_cast<int>(std::lround(std::cos(n * kTurn / 8) * kRadius)), b = static_cast<int>(std::lround(std::sin(n * kTurn / 8) * kRadius));
        for (const int side : {-1, 1}) {
            s.put(x0 + a, hub + b - 1, z + side, kCabins[static_cast<std::size_t>(n) % kCabins.size()]);
        }
    }
    for (const int side : {-2, 2}) {
        for (int h = 1; h <= 12; ++h) {
            const int spread = (12 - h) / 3;
            s.put(x0 - spread, foot + h, z + side, "light_gray_concrete");
            s.put(x0 + spread, foot + h, z + side, "light_gray_concrete");
        }
    }
}

// Asphalt with rows of coloured stones instead of a lawn.
void pave_park(const Site& s, const Area& park) {
    const BlockId grass = s.w.id("grass_block[snowy=false]");
    for (int z = s.w.z0(); z < s.w.z0() + region_size; ++z) {
        for (int x = s.w.x0(); x < s.w.x0() + region_size; ++x) {
            if (std::abs(x - kGate.x) > 220 || std::abs(z - kGate.z) > 220 || !s.free(x, z) || !holds(park.outline, x + 0.5, z + 0.5)) {
                continue;
            }
            const int y = ground_y(s.tile, x, z);
            if (s.w.get(x, y, z) == grass && on_ring(park.outline.outer, x + 0.5, z + 0.5).off > 6) {
                s.put(x, y, z, (x + z) % 9 == 0 ? "red_terracotta" : (x - z) % 9 == 0 ? "yellow_terracotta" : "smooth_stone");
                s.put(x, y + 1, z, "air");
            }
        }
    }
}

// The kiosk stands on a platform of its own at the pier's end.
bool kiosk_deck(int x, int z) { return x >= 575 && x <= 613 && z >= 5163 && z <= 5191; }

// The deck lies where the map has the pier's outline; lamps and benches along it.
void pier(const Site& s, const Area& a) {
    for (int z = s.w.z0(); z < s.w.z0() + region_size; ++z) {
        for (int x = s.w.x0(); x < s.w.x0() + region_size; ++x) {
            if (x < 560 || x > 1030 || z < 5050 || z > 5230 || (!holds(a.outline, x + 0.5, z + 0.5) && !kiosk_deck(x, z)) || ground_y(s.tile, x, z) > kPierDeck) {
                continue;
            }
            const bool pile = ((x % 8) + 8) % 8 == 0 && ((z % 8) + 8) % 8 == 0;
            for (int y = kPierDeck - 1; pile && y > s.w.bottom(); --y) {
                const BlockId there = s.w.get(x, y, z);
                if (there != air && !s.w.state(there).starts_with("minecraft:water")) {
                    break;
                }
                s.put(x, y, z, "smooth_stone");
            }
            if (s.field.owner(x, z) != -1) {
                continue;
            }
            const double off = kiosk_deck(x, z) ? 10 : distance_to(a.outline.outer, x + 0.5, z + 0.5);
            s.put(x, kPierDeck, z, off < 1 ? "light_gray_concrete" : (x * 2 + z * 5) % 19 == 0 ? "polished_andesite" : "smooth_stone");
            if (off < 1 && ((x % 14) + 14) % 14 == 0) {
                for (int h = 1; h <= 4; ++h) {
                    s.put(x, kPierDeck + h, z, h == 4 ? "sea_lantern" : "iron_bars");
                }
            } else if (off > 1.2 && off < 2.1 && ((x % 14) + 14) % 14 == 7) {
                s.put(x, kPierDeck + 1, z, stair("spruce", Dir::north));
            }
        }
    }
}

}  // namespace

void build_st_kilda(World& world, const Tile& tile, const Field& field) {
    const Site s{world, tile, field};
    for (const Area& a : tile.areas) {
        if (a.name == "Luna Park" && holds(a.outline, 1620, 5400)) {
            pave_park(s, a);
            scenic_railway(s, a);
            laughing_gate(s);
            big_wheel(s);
        } else if (a.name == "St Kilda Pier") {
            pier(s, a);
        }
    }
}

bool on_pier(double x, double z) { return kiosk_deck(static_cast<int>(x), static_cast<int>(z)); }

// The Palais Theatre of 1927: a cream front between two towers with copper domes, at its northern end.
void crown_palais(Job& j) {
    if (j.b.name != "Palais Theatre") {
        return;
    }
    const Frame f = frame_of(j.b.outline);
    const double end = f.uz > 0 ? -1 : 1;
    constexpr double kHalf = 3.2;
    const int high = j.high + 4;
    for (const double side : {-1.0, 1.0}) {
        const double u = end * (f.half_u - kHalf + 1), v = side * (f.half_v - kHalf);
        const Point c{f.x(u, v), f.z(u, v)};
        const Turned t{c, f.ux, f.uz};
        each_column(j.world, c, 6, [&](int x, int z) {
            const double a = std::abs(t.u(x, z)), b = std::abs(t.v(x, z)), most = std::max(a, b);
            if (most > kHalf) {
                return;
            }
            for (int h = j.high - 6; h <= high; ++h) {
                const bool wall = most > kHalf - 1, slit = std::min(a, b) < 0.7 && h > j.high - 4 && h < high - 1;
                if (wall || h == high) {
                    j.world.set(x, j.base + h, z, j.id(h == high ? "smooth_quartz" : slit ? "light_gray_stained_glass" : "smooth_sandstone"));
                }
            }
        });
        dome(j.world, c, kHalf, j.base + high, 4, "waxed_oxidized_copper", "waxed_oxidized_cut_copper", 8);
        rod(j.world, c, j.base + high + 4, 2);
    }
}

}  // namespace real::built

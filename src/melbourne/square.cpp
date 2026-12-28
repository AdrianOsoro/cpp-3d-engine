// The corner opposite the station: Federation Square with its broken facades, and St Paul's Cathedral with three spires.
#include <algorithm>
#include <array>
#include <cmath>

#include "core/noise.hpp"
#include "melbourne/town.hpp"
#include "metro/rooms.hpp"

namespace melbourne {

namespace {

using metro::Kit;
using metro::RoomKind;

// ---- Federation Square ----

// Its walls are made of triangles of zinc, glass and sandstone, no two next to each other alike. `a` runs along the wall.
enum class Tile : std::uint8_t { zinc, dark, stone, glass, open };
Tile tile_at(int a, int h, std::uint64_t seed) {
    constexpr int kWide = 5, kHigh = 4;
    const int i = (a + 1000) / kWide, k = (h + 1000) / kHigh;
    const double x = ((a + 1000) % kWide + 0.5) / kWide, y = ((h + 1000) % kHigh + 0.5) / kHigh;
    const bool leans = (i + k) % 2 == 0;
    const int half = (leans ? x > y : x + y > 1) ? 1 : 0;
    const std::uint64_t pick = hash_at(seed, i * 2 + half, 0, k) % 10;
    return pick < 3 ? Tile::zinc : pick < 5 ? Tile::dark : pick < 8 ? Tile::stone : Tile::glass;
}

struct Skins {
    BlockId zinc, dark, stone, glass, frame;
    BlockId of(Tile tile) const {
        switch (tile) {
            case Tile::zinc: return zinc;
            case Tile::dark: return dark;
            case Tile::stone: return stone;
            default: return glass;
        }
    }
};

// A building of several floors whose outline leans in and out from corner to corner.
struct Shard {
    Block b;
    int low, high;      // heights of its roof at two opposite corners
    std::uint64_t seed;
    int floors() const { return low / 5; }
    int roof(int x, int z) const {
        const double s = static_cast<double>(x - b.x0) / b.width(), t = static_cast<double>(z - b.z0) / b.depth();
        const double v = seed % 2 == 0 ? (s + t) / 2 : (1 - s + t) / 2;
        return static_cast<int>(std::lround(lerp(low, high, v)));
    }
};

void shard(const Town& t, const Shard& s, const Skins& skins, RoomKind kind, bool door_south) {
    const auto [x0, z0, x1, z1] = s.b;
    const int levels = s.floors();
    for (int z = z0; z <= z1; ++z) {
        for (int x = x0; x <= x1; ++x) {
            const bool wx = x == x0 || x == x1, wz = z == z0 || z == z1;
            const int top = s.roof(x, z);
            t.clear(x, 1, z, x, 24, z);
            t.set(x, 0, z, wx || wz ? "polished_andesite" : "spruce_planks");
            t.set(x, top, z, wx || wz ? skins.frame : t.id("light_gray_concrete"));
            for (int n = 1; n < levels && !(wx || wz); ++n) {
                t.set(x, n * 5, z, (x - x0) % 5 == 2 && (z - z0) % 5 == 2 ? "sea_lantern" : "light_gray_concrete");
            }
            if (!(wx || wz)) {
                if ((x - x0) % 5 == 2 && (z - z0) % 5 == 2) {
                    t.set(x, top - 1 - (top - 1) % 1, z, "sea_lantern");
                }
                continue;
            }
            const int a = wx ? z + 37 : x;
            for (int h = 1; h < top; ++h) {
                const Tile tile = tile_at(a, h, s.seed);
                t.set(x, h, z, skins.of(tile));
                // A frame stands out in front of some of the triangles, which gives the walls their depth.
                const int ox = wx ? (x == x0 ? -1 : 1) : 0, oz = wx ? 0 : (z == z0 ? -1 : 1);
                const bool edge = tile_at(a + 1, h, s.seed) != tile || tile_at(a, h + 1, s.seed) != tile;
                if (h > 4 && tile != Tile::glass && !edge && !(wx && wz) && hash_at(s.seed ^ 3, a / 5, 0, h / 4) % 3 != 0) {
                    t.fill(x + ox, h, z + oz, skins.of(tile));
                }
            }
        }
    }
    const int middle = (x0 + x1) / 2, z = door_south ? z1 : z0;
    const Kit k = t.kit(s.b, door_south ? Dir::south : Dir::north);
    const int du = k.width() / 2;
    k.clear(du - 1, 1, -1, du + 1, 3, 0);
    k.box(du - 2, 1, 0, du - 2, 3, 0, skins.frame);
    k.box(du + 2, 1, 0, du + 2, 3, 0, skins.frame);
    k.box(du - 2, 4, 0, du + 2, 4, 0, skins.frame);
    k.door(du - 1, 1, 0, Side::back, "birch");
    k.door(du, 1, 0, Side::back, "birch");
    k.door(du + 1, 1, 0, Side::back, "birch", true);
    if (levels > 1) {
        const std::vector<int> rises(static_cast<std::size_t>(levels - 1), 5);
        const int length = Kit::stairwell_length(rises);
        k.stairwell(k.width() - length - 1, 0, k.depth() - 6, rises, k.id("light_gray_concrete"), "polished_andesite", false);
        for (int n = 0; n < levels; ++n) {
            k.spot("gallery floor", 3, n * 5, 2);
        }
    }
    for (int n = 0; n < levels; ++n) {
        const Kit floor = k.raised(n * 5);
        if (n == 0) {
            metro::fit_room(k.part(1, 1, k.width() - 2, k.depth() - 8), kind, du - 1, s.seed);
            continue;
        }
        // Pictures on free-standing walls.
        static constexpr std::array kArt{"red_glazed_terracotta", "blue_glazed_terracotta", "yellow_glazed_terracotta", "white_glazed_terracotta", "orange_glazed_terracotta", "cyan_glazed_terracotta"};
        for (int u = 4; u < k.width() - 4; u += 6) {
            for (int v = 4; v < k.depth() - 8; v += 5) {
                for (int i = 0; i < 4; ++i) {
                    floor.furnish(u + i, 1, v, "white_concrete");
                    floor.put(u + i, 2, v, i == 0 || i == 3 ? "white_concrete" : std::string(kArt[static_cast<std::size_t>(u + v + n) % kArt.size()]) + "[facing=north]");
                    floor.put(u + i, 3, v, "white_concrete");
                }
            }
        }
    }
    t.spot("Federation Square building", middle, 0, z + (door_south ? 2 : -2));
}

void federation_square(const Town& t) {
    const Skins skins{t.id("light_gray_concrete"), t.id("gray_concrete"), t.id("orange_terracotta"), t.id("light_blue_stained_glass"), t.id("iron_block")};
    // The square itself: sandstone from the Kimberley in pink, ochre and purple, laid in long bent stripes.
    const std::array stones{t.id("polished_granite"), t.id("terracotta"), t.id("granite"), t.id("white_terracotta"), t.id("pink_terracotta"), t.id("brown_terracotta")};
    const auto paving = [&](int x, int z) {
        const double bent = x * 0.55 + z * 0.8 + 7 * noise2(0xfed, x / 13.0, z / 13.0);
        const auto stripe = static_cast<int>(std::floor(bent / 2.3));
        const auto piece = static_cast<int>(std::floor((x * 0.8 - z * 0.55) / 3.1 + stripe * 0.37));
        const std::uint64_t pick = hash_at(0xfed1, stripe, 0, piece) % 16;
        return stones[pick < 5 ? 0 : pick < 9 ? 1 : pick < 12 ? 2 : pick < 13 ? 3 : pick < 15 ? 4 : 5];
    };
    for (int z = 367; z <= 412; ++z) {
        for (int x = 320; x <= 377; ++x) {
            if (from_water(x + 0.5, z + 0.5) >= 1.5) {
                t.set(x, 0, z, paving(x, z));
            }
        }
    }
    shard(t, {{337, 368, 376, 380}, 15, 20, 0x11}, skins, RoomKind::bookcases, true);  // the moving image centre
    shard(t, {{358, 386, 376, 403}, 15, 19, 0x24}, skins, RoomKind::lounge, false);   // the gallery of Australian art
    shard(t, {{321, 393, 333, 402}, 10, 14, 0x35}, skins, RoomKind::cafe, false);     // the pub by the river
    shard(t, {{321, 368, 328, 375}, 6, 10, 0x47}, skins, RoomKind::waiting, true);    // the visitors' glass pavilion at the corner
    // The atrium: a tall street of glass between the two galleries, on a frame of steel triangles.
    for (int z = 381; z <= 385; ++z) {
        for (int x = 352; x <= 377; ++x) {
            t.set(x, 0, z, (x + z) % 2 == 0 ? "polished_andesite" : "polished_granite");
            t.set(x, 14, z, (x + z * 2) % 5 == 0 ? "iron_block" : "glass");
            if ((x * 3 + z) % 7 == 0) {
                t.set(x, 13, z, "iron_bars");
            }
        }
        for (int h = 1; h <= 13; ++h) {
            for (const int x : {352, 377}) {
                const bool frame = (z + h) % 4 == 0 || (z - h + 100) % 5 == 0;
                t.set(x, h, z, h <= 4 && z > 381 && z < 385 ? "air" : frame ? "iron_block" : "light_blue_stained_glass");
            }
        }
    }
    for (int x = 355; x < 377; x += 5) {
        t.set(x, 12, 383, "sea_lantern");
        t.set(x, 1, 381, stair("birch", Dir::north));
    }
    // The big screen on the gallery's wall, facing the square, with whatever is on tonight.
    t.box(345, 5, 381, 357, 13, 381, "black_concrete");
    for (int x = 346; x <= 356; ++x) {
        for (int h = 6; h <= 12; ++h) {
            // A game of football under a blue sky.
            const bool sky = h > 10, goal = (x == 349 || x == 351 || x == 353) && h > 7;
            t.set(x, h, 382, goal ? "white_concrete" : sky ? "light_blue_concrete" : h == 10 ? "blue_wool" : (x + h) % 5 == 0 ? "lime_concrete" : "green_concrete");
        }
    }
    for (const int x : {345, 357}) {
        t.box(x, 5, 382, x, 13, 382, "gray_concrete");
    }
    // Low steps to sit on across the square, deck chairs, and a few trees by the river.
    for (int x = 334; x <= 354; ++x) {
        const int z = 398 + (x - 334) / 7;
        t.set(x, 1, z, slab("polished_granite"));
        t.set(x, 1, z + 1, slab("polished_granite"));
        t.set(x, 1, z + 2, "polished_granite");
        if (x % 5 == 0) {
            t.set(x, 2, z + 2, "lantern[hanging=false]");
        }
    }
    static constexpr std::array kChairs{"red", "blue", "yellow", "lime", "orange"};
    for (int n = 0; n < 14; ++n) {
        const int x = 335 + n % 7 * 3, z = 388 + n / 7 * 4;
        t.set(x, 1, z, std::string(kChairs[static_cast<std::size_t>(n) % 5]) + "_wool_stairs[facing=south,half=bottom]");
    }
    for (int x = 338; x < 378; x += 8) {
        if (from_water(x, 408) > 3) {
            t.plant(x, 407, Plant::gum);
        }
    }
    t.spot("Federation Square", 340, 0, 390);
}

// ---- St Paul's Cathedral ----

class Cathedral {
public:
    explicit Cathedral(const Town& t)
        : t_(t), k_(t.kit({315, 329, 339, 345}, Dir::west)), wall_(t.world().mix({{"sandstone", 4}, {"cut_sandstone", 2}, {"smooth_sandstone", 1}})),
          band_(t.id("packed_mud")), trim_(t.id("smooth_sandstone")), slate_(t.world().mix({{"deepslate_tiles", 4}, {"polished_deepslate", 1}})) {}

    // Seen from Swanston Street: u runs from north to south, 17 wide, and v along the nave, 25 deep.
    void build() const {
        k_.box(0, 0, 0, kWide - 1, 0, kLong - 1, "polished_andesite");
        k_.clear(0, 1, 0, kWide - 1, 60, kLong - 1);
        nave();
        transept();
        for (const int u : {2, kWide - 3}) {
            tower(u, 2, 2, 22, 13);
        }
        front();
        tower(kMiddle, 15, 3, 27, 22);
        inside();
    }

private:
    static constexpr int kWide = 17, kLong = 25, kMiddle = 8, kEaves = 11;

    Mix stone(int h) const { return h % 5 == 4 ? Mix(band_) : wall_; }

    void lancet(int u, int h, int v, bool along_u, int tall) const {
        for (int i = 0; i < tall; ++i) {
            k_.put(u, h + i, v, i % 3 == 1 ? "blue_stained_glass" : i % 3 == 2 ? "red_stained_glass" : "purple_stained_glass");
        }
        k_.put(u, h - 1, v, trim_);
        k_.put(u, h + tall, v, trim_);
        for (const int side : {-1, 1}) {
            k_.put(u + (along_u ? side : 0), h + tall - 1, v + (along_u ? 0 : side), trim_);
        }
    }

    void nave() const {
        for (int v = 1; v < kLong; ++v) {
            for (int u = 2; u <= kWide - 3; ++u) {
                const bool side = u == 2 || u == kWide - 3, end = v == 1 || v == kLong - 1;
                for (int h = 1; h <= kEaves; ++h) {
                    if (side || end) {
                        k_.put(u, h, v, stone(h));
                    }
                }
            }
            // Buttresses between tall windows.
            for (const int u : {2, kWide - 3}) {
                const Side out = u == 2 ? Side::left : Side::right;
                if (v % 4 == 1) {
                    k_.box(u + du(out), 1, v, u + du(out), 8, v, wall_);
                    k_.put(u + du(out), 9, v, k_.stairs("sandstone", across(out)));
                    k_.box(u + 2 * du(out), 1, v, u + 2 * du(out), 4, v, wall_);
                    k_.put(u + 2 * du(out), 5, v, k_.stairs("sandstone", across(out)));
                    k_.put(u, kEaves + 1, v, "sandstone_wall");
                } else if (v % 4 == 3 && v < kLong - 1) {
                    lancet(u, 4, v, false, 5);
                }
            }
            roof(v);
        }
        // The great window at the east end.
        for (int u = -3; u <= 3; ++u) {
            const int top = 14 - std::abs(u) * std::abs(u) / 2;
            for (int h = 4; h <= top; ++h) {
                k_.put(kMiddle + u, h, kLong - 1, h == top || std::abs(u) == 3 || u % 2 != 0 ? Mix(trim_) : Mix(k_.id(h % 4 == 0 ? "yellow_stained_glass" : h % 3 == 0 ? "red_stained_glass" : "blue_stained_glass")));
            }
        }
    }

    void roof(int v) const {
        const std::string left = k_.stairs("deepslate_tile", Side::right), right = k_.stairs("deepslate_tile", Side::left);
        for (int n = 0; n <= 7; ++n) {
            const int h = kEaves + 1 + n, a = 1 + n, b = kWide - 2 - n;
            if (a < b) {
                k_.put(a, h, v, left);
                k_.put(b, h, v, right);
                if (v == 1 || v == kLong - 1) {
                    for (int u = a + 1; u < b; ++u) {
                        k_.put(u, h, v, stone(h));
                    }
                }
            } else {
                k_.put(kMiddle, h, v, slate_);
                k_.put(kMiddle, h + 1, v, v % 2 == 0 ? "iron_bars" : "air");
            }
        }
    }

    void transept() const {
        for (int v = 12; v <= 18; ++v) {
            const int from_middle = std::abs(v - 15);
            for (int u = 0; u < kWide; ++u) {
                const bool end = u == 0 || u == kWide - 1, side = from_middle == 3, inside_nave = u > 2 && u < kWide - 3;
                for (int h = 1; h <= kEaves + 4 - from_middle; ++h) {
                    if (end || (side && !inside_nave && h <= kEaves)) {
                        k_.put(u, h, v, stone(h));
                    } else if (!inside_nave && h <= kEaves) {
                        k_.put(u, h, v, air);
                    }
                }
                const int h = kEaves + 5 - from_middle;
                if (u < 3 + from_middle * 0 + (kEaves + 5 - from_middle - 11) || u > kWide - 4 - (h - 11)) {
                    k_.put(u, h, v, from_middle == 0 ? Mix(slate_) : Mix(k_.id(k_.stairs("deepslate_tile", v < 15 ? Side::back : Side::front))));
                }
            }
        }
        for (const int u : {0, kWide - 1}) {
            for (int a = -1; a <= 1; ++a) {
                for (int h = 4; h <= 10 - std::abs(a); ++h) {
                    k_.put(u, h, 15 + a, h > 7 ? "red_stained_glass" : a == 0 ? "smooth_sandstone" : "blue_stained_glass");
                }
            }
        }
    }

    // A square tower with corner pinnacles, bells behind louvres, and a tall stone spire.
    void tower(int cu, int cv, int half, int top, int spire) const {
        const int from = half == 3 ? kEaves + 2 : 1;
        for (int h = from; h <= top; ++h) {
            for (int a = -half; a <= half; ++a) {
                for (int b = -half; b <= half; ++b) {
                    const bool edge = std::max(std::abs(a), std::abs(b)) == half;
                    if (!edge) {
                        k_.put(cu + a, h, cv + b, h == top || h == from + (half == 3 ? 0 : -99) ? trim_ : air);
                        continue;
                    }
                    const int along = std::abs(a) == half ? b : a;
                    const bool belfry = h >= top - 7 && h <= top - 2 && std::abs(along) <= half - 1 && along % 2 != (half == 3 ? 1 : 0) && std::abs(a) != std::abs(b);
                    k_.put(cu + a, h, cv + b, belfry ? Mix(k_.id("deepslate_tile_wall")) : h == top || h == top - 8 ? Mix(trim_) : stone(h));
                }
            }
        }
        for (int h = 0; h <= spire; ++h) {
            const double r = (half + 0.6) * (1 - static_cast<double>(h) / spire);
            for (int a = -half; a <= half; ++a) {
                for (int b = -half; b <= half; ++b) {
                    if (std::abs(a) + std::abs(b) <= r * 1.35 && std::max(std::abs(a), std::abs(b)) <= r + 0.2) {
                        k_.put(cu + a, top + 1 + h, cv + b, h % 6 == 5 ? Mix(band_) : wall_);
                    }
                }
            }
        }
        for (int h = spire / 3; h < spire * 2 / 3; h += 4) {
            const int r = static_cast<int>((half + 0.6) * (1 - static_cast<double>(h) / spire));
            for (const Side s : all_sides) {
                k_.put(cu + du(s) * (r + 1), top + 1 + h, cv + dv(s) * (r + 1), k_.stairs("sandstone", across(s)));
            }
        }
        k_.box(cu, top + 1 + spire, cv, cu, top + 3 + spire, cv, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
        for (const int a : {-half, half}) {
            for (const int b : {-half, half}) {
                k_.put(cu + a, top + 1, cv + b, trim_);
                k_.box(cu + a, top + 2, cv + b, cu + a, top + (half == 3 ? 5 : 3), cv + b, "sandstone_wall");
            }
        }
    }

    void front() const {
        // Between the towers: three doors under pointed arches, and a round window.
        for (int u = 5; u <= 11; ++u) {
            for (int h = 1; h <= 17; ++h) {
                const int a = std::abs(u - kMiddle);
                if (h <= 17 - a) {
                    k_.put(u, h, 1, stone(h));
                }
                const double r = std::hypot(u - kMiddle, h - 11);
                if (r < 2.9) {
                    k_.put(u, h, 1, r > 2.2 ? Mix(trim_) : Mix(k_.id(r < 0.8 ? "yellow_stained_glass" : (u + h) % 2 == 0 ? "red_stained_glass" : "blue_stained_glass")));
                }
            }
        }
        for (int a = -1; a <= 1; ++a) {
            k_.clear(kMiddle + a, 1, 0, kMiddle + a, a == 0 ? 5 : 4, 1);
        }
        k_.put(kMiddle - 1, 4, 1, k_.stairs("smooth_sandstone", Side::left, true));
        k_.put(kMiddle + 1, 4, 1, k_.stairs("smooth_sandstone", Side::right, true));
        k_.put(kMiddle, 5, 1, trim_);
        k_.door(kMiddle - 1, 1, 1, Side::back, "dark_oak");
        k_.door(kMiddle, 1, 1, Side::back, "dark_oak");
        k_.door(kMiddle + 1, 1, 1, Side::back, "dark_oak", true);
        k_.box(kMiddle - 1, 3, 1, kMiddle + 1, 3, 1, "orange_stained_glass");
        k_.spot("cathedral door", kMiddle, 0, 0);
    }

    void inside() const {
        for (int v = 2; v < kLong - 1; ++v) {
            for (int u = 3; u <= kWide - 4; ++u) {
                k_.put(u, 0, v, (u + v) % 2 == 0 ? "polished_diorite" : (u / 2 + v / 2) % 2 == 0 ? "red_terracotta" : "black_terracotta");
            }
            k_.put(kMiddle, 0, v, "red_wool");
        }
        // Striped columns carry the arches; pews between them.
        for (int v = 5; v < 21; v += 4) {
            for (const int u : {5, 11}) {
                for (int h = 1; h <= kEaves; ++h) {
                    k_.put(u, h, v, h % 2 == 0 ? "polished_granite" : "smooth_sandstone");
                }
                for (const Side s : all_sides) {
                    k_.put(u + du(s), kEaves, v + dv(s), k_.stairs("smooth_sandstone", across(s), true));
                }
            }
            k_.put(kMiddle, kEaves + 1, v, "iron_chain[axis=y]");
            k_.box(kMiddle, kEaves - 2, v, kMiddle, kEaves, v, "iron_chain[axis=y]");
            k_.put(kMiddle, kEaves - 3, v, "lantern[hanging=true]");
        }
        for (int v = 4; v <= 12; v += 2) {
            for (int u = 4; u <= 12; ++u) {
                if (std::abs(u - kMiddle) > 1) {
                    k_.furnish(u, 1, v, k_.stairs("dark_oak", Side::front));
                }
            }
        }
        for (int u = 6; u <= 10; ++u) {
            k_.put(u, 1, 20, "smooth_sandstone_slab[type=bottom]");
            k_.box(u, 1, 21, u, 1, 23, "smooth_sandstone");
        }
        k_.box(7, 2, 22, 9, 2, 22, "white_wool");
        k_.put(kMiddle, 3, 22, "gold_block");
        k_.put(7, 3, 22, "white_candle[candles=3,lit=true,waterlogged=false]");
        k_.put(9, 3, 22, "white_candle[candles=3,lit=true,waterlogged=false]");
        // The organ stands in the north transept.
        for (int v = 13; v <= 17; ++v) {
            k_.box(1, 1, v, 1, 3, v, "dark_oak_planks");
            k_.box(1, 4, v, 1, 6 + (v % 2) * 2, v, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
        }
        for (const int v : {8, 14, 19}) {
            k_.put(3, 6, v, "sea_lantern");
            k_.put(kWide - 4, 6, v, "sea_lantern");
        }
        k_.spot("cathedral nave", kMiddle, 0, 12);
    }

    const Town& t_;
    Kit k_;
    Mix wall_;
    BlockId band_, trim_;
    Mix slate_;
};

}  // namespace

void build_square(const Town& t) {
    federation_square(t);
    Cathedral(t).build();
}

}  // namespace melbourne

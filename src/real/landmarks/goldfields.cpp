// The goldfields' grand buildings of the 1870s to 1890s in Ballarat and Bendigo, and Sovereign Hill, the gold town of the 1850s
// built again. Outlines and names are the map's; it seldom knows their heights. Sacred Heart Cathedral's spire is 86.6 m
// high, the clock tower of Bendigo's post office 43 m (en.wikipedia.org); the other heights and where a tower stands on its
// building are judged by eye.
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

#include "real/country.hpp"
#include "real/landmarks/towns.hpp"

namespace real::built {

namespace {

enum class Crown : std::uint8_t { none, clock_tower, spire, corner_domes };
struct Stately {
    std::string_view name;
    Point near;              // the same name stands in other towns too
    const char *wall, *second, *trim;
    int high;                // to the parapet
    Windows windows;
    Crown crown = Crown::none;
    int top = 0;             // of the tower
    double at_u = 0, at_v = 0;  // where it stands: -1 to 1 along and across the building
    bool balconies = false;
};
constexpr std::array kStately{
    Stately{"Ballarat Town Hall", {-101037, -13822}, "white_terracotta", "calcite", "smooth_quartz", 16, Windows::arched, Crown::clock_tower, 38, 0, -0.75},
    Stately{"Old Post Office", {-100914, -13933}, "smooth_sandstone", "white_terracotta", "smooth_quartz", 13, Windows::arched, Crown::clock_tower, 24, 0.8, 0.5},
    Stately{"Former Mining Exchange", {-100902, -13976}, "smooth_sandstone", "sandstone", "smooth_sandstone", 11, Windows::arched},
    Stately{"Ballarat Mechanics Institute", {-100866, -13824}, "smooth_sandstone", "white_terracotta", "smooth_quartz", 13, Windows::arched},
    Stately{"Ballarat Fine Art Gallery", {-100911, -14049}, "cut_sandstone", "smooth_sandstone", "smooth_sandstone", 12, Windows::arched},
    Stately{"Old Law Courts", {-100851, -13966}, "bricks", "granite", "smooth_sandstone", 11, Windows::arched},
    Stately{"Ballarat Station", {-100817, -14247}, "white_terracotta", "smooth_sandstone", "smooth_quartz", 9, Windows::arched, Crown::clock_tower, 27, 0, 0.2},
    Stately{"Shamrock Hotel", {-77066, -107643}, "smooth_sandstone", "white_terracotta", "smooth_quartz", 19, Windows::arched, Crown::corner_domes, 0, 0, 0, true},
    Stately{"Bendigo Post Office", {-77123, -107700}, "smooth_sandstone", "cut_sandstone", "smooth_quartz", 16, Windows::arched, Crown::clock_tower, 43, 0, 0},
    Stately{"Bendigo Town Hall", {-76906, -107641}, "white_terracotta", "smooth_sandstone", "smooth_quartz", 14, Windows::arched, Crown::clock_tower, 30, 0.8, 0},
    Stately{"Sacred Heart Cathedral", {-77630, -107387}, "sandstone", "cut_sandstone", "smooth_sandstone", 24, Windows::lancet, Crown::spire, 86},
};
constexpr double kSamePlace = 60;

const Stately* stately_of(const Building& b) {
    if (b.name.empty()) {
        return nullptr;
    }
    const Frame f = frame_of(b.outline);
    for (const Stately& s : kStately) {
        if (b.name == s.name && std::hypot(f.cx - s.near.x, f.cz - s.near.z) < kSamePlace) {
            return &s;
        }
    }
    return nullptr;
}

void dress_stately(Job& j, const Stately& s) {
    Look& l = j.look;
    l = Look{};
    l.style = Style::civic;
    l.wall = {{s.wall, 4}, {s.second, 1}}, l.trim = l.trim_family = s.trim;
    l.windows = s.windows, l.bay = 5, l.wide = 2, l.glass = "gray_stained_glass";
    l.storey = 5, l.ground = 6, l.cornice = l.pilasters = l.bands = true;
    l.floor = "spruce_planks", l.partition = "white_terracotta", l.wood = "dark_oak";
    l.use_ground = Use::lobby, l.use_upper = s.balconies ? Use::hotel : Use::office;
    if (s.crown == Crown::spire) {
        l.storey = l.ground = 100, l.bands = l.cornice = l.parapet = false;
        l.glass = "yellow_stained_glass", l.roof_kind = RoofKind::hipped, l.roof = "deepslate_tiles", l.roof_slab = "deepslate_tile_slab";
        l.floor = "polished_andesite", l.use_ground = Use::church, l.use_upper = Use::empty;
    }
    if (j.b.name == "Ballarat Station") {
        l.use_ground = Use::station;
    }
    if (!j.b.height_measured || s.high > j.high) {
        j.high = s.high;
    }
}

void crown_stately(Job& j, const Stately& s) {
    if (s.crown != Crown::spire) {
        iron_roof(j);
    }
    const Frame f = frame_of(j.b.outline);
    const Point at{f.x(s.at_u * f.half_u, s.at_v * f.half_v), f.z(s.at_u * f.half_u, s.at_v * f.half_v)};
    const Turned t{at, f.ux, f.uz};
    if (s.crown == Crown::clock_tower) {
        constexpr double kHalf = 3.4;
        const int point = std::max(5, (s.top - s.high) / 4), shaft = s.top - point - 2;
        const int from = j.base + eaves_of(j) - 1;
        belfry(j.world, t, kHalf, from, j.base + shaft - from, s.wall, s.trim);
        clocks(j.world, t, kHalf, j.base + shaft - 4);
        dome(j.world, at, kHalf - 0.4, j.base + shaft, point, "waxed_oxidized_cut_copper", s.trim, 8);
        rod(j.world, at, j.base + shaft + point, 3);
    } else if (s.crown == Crown::spire) {
        constexpr double kHalf = 5.5;
        constexpr int kShaft = 46, kSkin = 1;
        const int from = j.base + eaves_of(j) - 2;
        belfry(j.world, t, kHalf, from, j.base + kShaft - from, s.wall, s.trim);
        spire(j.world, t, kHalf - kSkin, j.base + kShaft, s.top - kShaft, true, s.wall, s.trim);
        for (const double u : {-1.0, 1.0}) {
            for (const double v : {-1.0, 1.0}) {
                const double off = kHalf - 1;
                const Turned small{{at.x + (u * f.ux - v * f.uz) * off, at.z + (u * f.uz + v * f.ux) * off}, f.ux, f.uz};
                spire(j.world, small, 1.4, j.base + kShaft, 12, false, s.trim, s.trim);
            }
        }
    } else if (s.crown == Crown::corner_domes) {
        for (const double u : {-1.0, 0.0, 1.0}) {
            const double half = u == 0 ? 3.4 : 4;
            const Point c{f.x(u * (f.half_u - half - 1), 0), f.z(u * (f.half_u - half - 1), 0)};
            drum(j.world, c, half, j.base + j.high, 4, s.wall, s.trim, "gray_stained_glass", 8);
            dome(j.world, c, half, j.base + j.high + 4, 5, "gray_concrete", s.trim, 8);
            rod(j.world, c, j.base + j.high + 9, 3);
        }
    }
    if (!s.balconies) {
        return;
    }
    // Floors of iron lace along the street, storey over storey.
    constexpr int kDeep = 3, kPosts = 5;
    const BlockId boards = j.id("smooth_stone"), lace = j.id("iron_bars"), post = j.id(s.trim), iron = j.id(slab("gray_concrete", true));
    for (const WallSpot& w : j.shape.walls) {
        if (street_beyond(j, w) <= kDeep || j.shape.faces[static_cast<std::size_t>(w.face)].courtyard) {
            continue;
        }
        for (std::size_t k = 1; k + 1 < j.floors.size(); ++k) {
            const int low = j.floors[k], up = std::min(j.floors[k + 1], low + 5);
            for (int n = 1; n <= kDeep; ++n) {
                const int x = w.x + n * dx(w.out), z = w.z + n * dz(w.out);
                j.jut(x, low, z, boards);
                if (k + 2 == j.floors.size()) {
                    j.jut(x, up, z, iron);
                }
                if (n < kDeep) {
                    continue;
                }
                j.jut(x, low + 1, z, lace), j.jut(x, up - 1, z, lace);
                const bool posted = w.i % kPosts == 0;
                for (int h = k == 1 ? ground_y(j.tile, x, z) - j.base + 1 : low + 1; posted && h < up; ++h) {
                    j.jut(x, h, z, post, true);
                }
            }
        }
    }
}

// Sovereign Hill's streets: boarded or brick shops of one or two storeys with false fronts, canvas and mining sheds.
constexpr Point kSovereignHill{-99985, -12375};
constexpr double kHillWide = 200;

bool in_gold_town(const Job& j) {
    const Frame f = frame_of(j.b.outline);
    return real::built::in_gold_town(f.cx, f.cz);
}

void dress_gold_town(Job& j) {
    const std::string_view name = j.b.name;
    const auto has = [&](std::initializer_list<std::string_view> words) { return std::ranges::any_of(words, [&](std::string_view w) { return name.contains(w); }); };
    static constexpr std::array<const char*, 7> kBoards{"white_concrete", "birch_planks", "pale_oak_planks", "oak_planks", "smooth_sandstone", "light_gray_concrete", "white_terracotta"};
    constexpr int kTallest = 8, kShopHigh = 6;
    Rng rng(hash_at(j.seed, 5, 2, 9));
    Look& l = j.look;
    l = Look{};
    const bool canvas = has({"Tent", "tent"}), works = has({"Mine", "Engine", "Battery", "Blacksmith", "Smelting", "Works", "Workshop", "Wheelwright", "Stables", "Timber"});
    const bool brick = has({"Bank", "Post Office", "Gold Office", "Foundry"}), hotel = has({"Hotel", "Theatre"});
    l.style = works ? Style::weatherboard : Style::victorian;
    l.wall = {{canvas ? "white_wool" : works ? "spruce_planks" : brick ? "smooth_sandstone" : rng.of(kBoards), 1}};
    l.trim = brick ? "smooth_quartz" : "stripped_oak_log[axis=y]", l.trim_family = brick ? "smooth_quartz" : "oak";
    l.windows = Windows::sash, l.glass = "glass", l.bay = 4, l.wide = 2, l.storey = 4, l.ground = 4;
    l.roof = "light_gray_concrete", l.roof_slab = "light_gray_concrete_slab", l.wood = "spruce", l.floor = "spruce_planks", l.partition = "birch_planks", l.step = "spruce";
    l.use_ground = l.use_upper = works ? Use::warehouse : hotel ? Use::hotel : Use::shops;
    if (works || canvas) {
        l.roof_kind = RoofKind::gabled, l.parapet = false;
    } else {
        l.shops = true, l.veranda = false, l.pediment = true, l.cornice = brick;
    }
    if (hotel) {
        l.use_ground = Use::lobby;
    }
    if (!j.b.height_measured) {
        j.high = hotel ? kTallest : canvas ? 3 : std::min(j.high, kShopHigh);
    }
}

}  // namespace

bool in_gold_town(double x, double z) { return std::hypot(x - kSovereignHill.x, z - kSovereignHill.z) < kHillWide; }

double stately_height(const Building& b) {
    const Stately* s = stately_of(b);
    return s == nullptr ? 0 : std::max(s->high, s->top) + 6;  // with a rod or a cross
}

void dress_goldfields(Job& j) {
    if (const Stately* s = stately_of(j.b)) {
        dress_stately(j, *s);
    } else if (in_gold_town(j)) {
        dress_gold_town(j);
    }
}

void crown_goldfields(Job& j) {
    if (const Stately* s = stately_of(j.b)) {
        crown_stately(j, *s);
    } else if (in_gold_town(j) && j.look.shops) {
        iron_roof(j);
        front_verandah(j, 0);  // its streets have no footpaths: the posts stand at the edge of the dirt
    }
}

}  // namespace real::built

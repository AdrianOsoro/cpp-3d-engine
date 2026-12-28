#include "real/landmarks/landmarks.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "real/landmarks/pieces.hpp"
#include "real/landmarks/towns.hpp"

namespace real::built {

namespace {

// Everything a builder of houses might have hung on the walls comes off.
void plain(Look& l) {
    l.shops = l.veranda = l.lace = l.fins = l.cornice = l.pilasters = l.pediment = l.bands = false;
    l.balconies = Balconies::none, l.roof_kind = RoofKind::flat, l.parapet = true;
}

void classical(Look& l, const char* wall, const char* second, const char* trim) {
    plain(l);
    l.style = Style::civic;
    l.wall = {{wall, 4}, {second, 1}};
    l.trim = trim, l.trim_family = trim;
    l.windows = Windows::arched, l.bay = 5, l.wide = 2, l.glass = "gray_stained_glass";
    l.cornice = l.pilasters = l.bands = true;
}

void curtain(Look& l, const char* glass, const char* spandrel, const char* mullion, int bay) {
    plain(l);
    l.style = Style::glass_tower;
    l.windows = Windows::curtain;
    l.glass = glass, l.spandrel = spandrel, l.mullion = mullion, l.trim = mullion;
    l.wall = {{mullion, 1}};
    l.bay = bay, l.wide = bay - 1;
}

struct Cathedral {
    std::string_view name;
    const char *wall, *second, *trim, *roof;
    // Of the spires. The survey from the air missed those of St Patrick's: 105 m and 61.9 m, en.wikipedia.org and
    // churchhistories.net.au.
    int main_top, side_top;
};
constexpr std::array kCathedrals{Cathedral{"Paul's Cathedral", "sandstone", "cut_sandstone", "smooth_sandstone", "deepslate_tiles", 93, 54},
                                 Cathedral{"Patrick's Cathedral", "deepslate_bricks", "polished_deepslate", "smooth_sandstone", "deepslate_tiles", 105, 62}};
const Cathedral* cathedral_of(const Building& b) {
    for (const Cathedral& c : kCathedrals) {
        if (b.name.contains(c.name)) {
            return &c;
        }
    }
    return nullptr;
}
constexpr int kNave = 14;  // the towers stand on the walls of the nave from here on

constexpr std::string_view kBand = "mud_bricks";
constexpr int kCourses = 4;

void dress_cathedral(Job& j, const Cathedral& c) {
    Look& l = j.look;
    plain(l);
    l.style = Style::church;
    l.wall = {{c.wall, 4}, {c.second, 1}};
    l.trim = c.trim, l.trim_family = "smooth_sandstone", l.plinth = c.second;
    l.windows = Windows::lancet, l.bay = 5, l.wide = 2, l.glass = "yellow_stained_glass";
    l.storey = l.ground = 100, l.pilasters = true;
    l.use_ground = Use::church, l.use_upper = Use::empty;
    l.floor = "polished_andesite", l.partition = "spruce_planks";
    l.roof = c.roof, l.roof_slab = std::string(c.roof).substr(0, std::string_view(c.roof).size() - 1) + "_slab";
    if (j.b.name == "St Paul's Cathedral") {
        l.bay = 8, l.wide = 4;
        if (j.high <= 5) {
            l.roof = "smooth_sandstone", l.parapet = l.pilasters = false;  // the terrace
        }
    }
    if (j.high >= 18) {
        l.roof_kind = RoofKind::hipped, l.parapet = false;
    }
}

// A pointed doorway in a porch of its own, stepping back in orders. `along_u`: in an end wall; `at` and `out` say where its middle
// lies along that wall and on which side of the building the wall is.
struct Portal {
    bool end_wall;
    int out;
    double at, half;
};

void portal(Job& j, const Cathedral& c, const Portal& p) {
    const Frame f = frame_of(j.b.outline);
    const Turned t{{f.cx, f.cz}, f.ux, f.uz};
    constexpr double kProud = 2.5, kInto = 1.6;
    double face = p.end_wall ? f.half_u : f.half_v;
    const auto on_wall = [&](double off) { return p.end_wall ? Point{f.x(p.out * off, p.at), f.z(p.out * off, p.at)} : Point{f.x(p.at, p.out * off), f.z(p.at, p.out * off)}; };
    while (face > 1 && !holds(j.b.outline, on_wall(face).x, on_wall(face).z)) {
        face -= 0.25;  // the frame lies outside of walls that step back
    }
    const double spring = p.half * 1.8 + 1, rise = p.half * 1.9;
    const int foot = j.base;
    const BlockId trim = j.id(c.trim), wall = j.id(c.wall), band = j.id(kBand), leaf = j.id("dark_oak_planks"), glass = j.id("yellow_stained_glass");
    const Point middle = on_wall(face);
    each_column(j.world, middle, p.half + 6, [&](int x, int z) {
        const double a = std::abs((p.end_wall ? t.v(x, z) : t.u(x, z)) - p.at), d = (p.end_wall ? t.u(x, z) : t.v(x, z)) * p.out - face;
        const int owner = j.field.owner(x, z);
        constexpr float kFootpath = 2;
        if (d < -kInto - 1 || d > kProud || a > p.half + 2.4 || (owner == -1 && j.field.street(x, z) < kFootpath)) {
            return;
        }
        const int ground = std::min(ground_y(j.tile, x, z), foot);
        const double open = p.half * (0.72 + 0.28 * std::clamp((d + kInto) / (kProud + kInto), 0.0, 1.0));
        const double roof = spring + rise + 3 - a * 1.1;
        if (d >= -kInto) {
            for (int y = ground; y <= foot; ++y) {
                j.world.set(x, y, z, wall);
            }
            for (int h = 1; h <= roof; ++h) {
                const double over = std::max(0.0, (h - spring) / rise), wide = over >= 1 ? 0 : open * (1 - std::pow(over, 1.7));
                const bool within = a < wide, tympanum = within && h > spring && d < -kInto + 1.1;
                const BlockId stone = h > roof - 1.2 || (h <= spring + rise + 1 && a < wide + 1.1) ? trim : h % kCourses == 0 ? band : wall;
                j.world.set(x, foot + h, z, tympanum ? glass : within ? (d < -kInto + 1.1 && a > open - 0.9 ? leaf : air) : stone);
            }
        } else if (a < open - 0.9) {
            for (int h = 1; h <= 3; ++h) {
                j.world.set(x, foot + h, z, air);  // the way in
            }
        }
    });
}

// St Paul's: courses of darker stone in all walls, three doorways below the twin towers and one to Swanston Street. That the
// side door lies where it is drawn is a guess.
void finish_st_pauls(Job& j) {
    const std::array plain_stone{j.id(j.look.wall.front().first), j.id(j.look.wall.back().first), j.id(j.look.trim)};
    const BlockId band = j.id(kBand);
    for (const WallSpot& s : j.shape.walls) {
        for (int n = 0; n <= 1; ++n) {
            const int x = s.x + n * dx(s.out), z = s.z + n * dz(s.out);
            for (int h = j.lowest + 1; h < j.high && j.world.inside(x, j.base + h, z); ++h) {
                if (h % kCourses == 0 && std::ranges::contains(plain_stone, j.world.get(x, j.base + h, z))) {
                    j.world.set(x, j.base + h, z, band);
                }
            }
        }
    }
    // The nave is built after the terrace round it. Before the doors that lies level with the floor and ends in steps.
    constexpr float kTerrace = 5;
    if (j.lowest != 0 || j.b.height < kTerrace) {
        return;
    }
    const auto terrace = std::ranges::find_if(j.tile.buildings, [&](const Building& b) { return b.name == j.b.name && b.from < 3 && b.height < kTerrace; });
    if (terrace == j.tile.buildings.end()) {
        return;
    }
    const int around = static_cast<int>(terrace - j.tile.buildings.begin());
    const Frame f = frame_of(j.b.outline), edge = frame_of(terrace->outline);
    const Turned t{{f.cx, f.cz}, f.ux, f.uz};
    constexpr double kFrontHalf = 14, kSideAt = 14, kSideHalf = 4;
    const BlockId full = j.id(j.look.wall.front().first), low = j.id("smooth_sandstone_slab[type=bottom,waterlogged=false]"), floor = j.id("smooth_sandstone");
    each_column(j.world, t.c, edge.half_u + edge.half_v, [&](int x, int z) {
        const double u = t.u(x, z), v = t.v(x, z);
        const bool front = u > f.half_u && std::abs(v) < kFrontHalf, side = v > f.half_v && std::abs(u - kSideAt) < kSideHalf;
        const int owner = j.field.owner(x, z);
        if ((!front && !side) || (owner != -1 && owner != around)) {
            return;
        }
        // How far it is to the footpath, straight ahead.
        constexpr int kDeepest = 12;
        const double ax = front ? f.ux : -f.uz, az = front ? f.uz : f.ux;
        int in = 0, ground = ground_y(j.tile, x, z);
        while (owner != -1 && in < kDeepest) {
            const int ox = static_cast<int>(std::floor(x + 0.5 + ax * (in + 1))), oz = static_cast<int>(std::floor(z + 0.5 + az * (in + 1)));
            if (j.field.owner(ox, oz) == -1) {
                ground = ground_y(j.tile, ox, oz);
                break;
            }
            ++in;
        }
        for (int y = ground + 1; y <= j.base + 5; ++y) {
            if (owner != -1 || j.field.street(x, z) > 0) {
                j.world.set(x, y, z, air);
            }
        }
        if (owner == -1) {
            return;
        }
        const int halves = std::min(in + 1, 2 * std::max(0, j.base - ground));
        for (int h = 0; h * 2 <= halves + 1; ++h) {
            j.world.set(x, ground + h, z, h * 2 <= halves ? (h * 2 + 1 >= halves ? floor : full) : low);
        }
    });
    const Cathedral* c = cathedral_of(j.b);
    portal(j, *c, {true, 1, 0, 3});
    portal(j, *c, {true, 1, -9.4, 2});
    portal(j, *c, {true, 1, 9.4, 2});
    portal(j, *c, {false, 1, kSideAt, 2.4});
}

// Towers are measured as boxes that begin in the air above the nave; here they stand on it.
bool build_cathedral_tower(Job& j, const Cathedral& c) {
    if (j.lowest < 20 || j.shape.area > 260) {
        return false;
    }
    const Frame f = frame_of(j.b.outline);
    const Turned t{{f.cx, f.cz}, f.ux, f.uz};
    const double half = std::max(3.4, std::sqrt(j.shape.area) / 2);
    if (j.lowest > 50) {
        return true;  // the spire itself, which the part below it has built already
    }
    const bool main = j.shape.area > 100;
    const int top = main ? c.main_top : c.side_top;
    const int shaft = std::min(j.high, kNave + (top - kNave) * 6 / 10);
    belfry(j.world, t, half, j.base + kNave, shaft - kNave, c.wall, c.trim);
    spire(j.world, t, half - 1, j.base + shaft, top - shaft, true, c.wall, c.trim);
    return true;
}

// The Arts Centre's theatres carry no name in the map; only their place tells.
constexpr Point kArtsCentre{167, 382};
bool is_arts_centre(const Job& j) {
    const Frame f = frame_of(j.b.outline);
    return j.b.name.empty() && j.b.part && std::hypot(f.cx - kArtsCentre.x, f.cz - kArtsCentre.z) < 4;
}

// North and south, eight Doric columns carry a pediment each (Victorian Heritage Database, Shrine of Remembrance).
void shrine_porticoes(Job& j) {
    const Frame f = frame_of(j.b.outline);
    const Turned t{{f.cx, f.cz}, f.ux, f.uz};
    constexpr double kDeep = 5, kColumns = 8, kApart = 3.2, kWide = kColumns * kApart / 2;
    const int foot = j.base + j.lowest, top = j.base + j.high, beam = top - 3;
    const BlockId column = j.id("polished_diorite"), stone = j.id("polished_andesite"), wall = j.id("andesite"), floor = j.id("smooth_stone"), lamp = j.id("sea_lantern");
    each_column(j.world, t.c, f.half_u + 6, [&](int x, int z) {
        const double u = std::abs(t.u(x, z)), v = t.v(x, z), off = std::abs(v), in = f.half_u + 1 - u;
        if (in < 0 || in > kDeep + 1.2 || off > kWide) {
            return;
        }
        const int gable = top + static_cast<int>((kWide - off) * 0.42);
        const double nearest = std::abs(std::remainder(v + kApart / 2, kApart));
        const bool pillar = in < 1.3 && nearest < 0.55, back = in > kDeep, door = back && off < 1.6;
        j.world.set(x, foot, z, floor);
        for (int y = foot + 1; y <= gable; ++y) {
            const bool open = y < beam;
            j.world.set(x, y, z, !open ? stone : pillar ? column : back && !(door && y < foot + 7) ? wall : air);
        }
        if (in > 2 && in < 3 && nearest > 1.1) {
            j.world.set(x, beam, z, lamp);
        }
    });
}

// A wide flight from the forecourt up to a terrace, at both ends of it: half a step a block, so that nobody has to jump. It
// starts before the wall, wherever the outline has that, and ends at `inner` from the middle.
void grand_steps(Job& j, double half_wide, double inner, std::string_view stone) {
    constexpr double kBefore = 6;
    const Frame f = frame_of(j.b.outline);
    const Turned t{{f.cx, f.cz}, f.ux, f.uz};
    const int top = j.deck();
    const BlockId full = j.id(stone), low = j.id(slab(std::string(stone)));
    std::array<double, 2> edge{inner, inner};
    for (const int end : {0, 1}) {
        while (edge[static_cast<std::size_t>(end)] < f.half_u) {
            const double u = (edge[static_cast<std::size_t>(end)] + 1) * (end == 0 ? 1 : -1);
            if (!holds(j.b.outline, f.x(u, 0), f.z(u, 0))) {
                break;
            }
            edge[static_cast<std::size_t>(end)] += 1;
        }
    }
    each_column(j.world, t.c, f.half_u + f.half_v, [&](int x, int z) {
        const double u = t.u(x, z), side = std::abs(t.v(x, z)), from = edge[u > 0 ? 0 : 1] + kBefore, in = from - std::abs(u);
        const int owner = j.field.owner(x, z);
        if (in < 0 || std::abs(u) < inner || side > half_wide || (owner != -1 && owner != j.index)) {
            return;
        }
        const int halves = std::clamp(static_cast<int>(in / (from - inner) * top * 2) + 1, 1, top * 2);
        const bool cheek = side > half_wide - 1 && owner != -1;
        for (int h = 1; h <= j.high + 1; ++h) {
            j.world.set(x, j.base + h, z, h * 2 <= halves || (cheek && h <= top) ? full : h * 2 == halves + 1 && !cheek ? low : air);
        }
    });
}

// Parliament's front to Spring Street: a row of Doric columns between the wings. Before it a flight
// as wide as the columns comes down to the street, half a step a block.
void parliament_front(Job& j) {
    const Frame f = frame_of(j.b.outline);
    const Turned t{{f.cx, f.cz}, f.ux, f.uz};
    const double street = f.uz > 0 ? 1 : -1;  // v grows to the west if the long side runs south
    constexpr double kHalf = 22, kDeep = 4, kApart = 4.4;
    constexpr int kBeam = 18, kTop = 22;
    const BlockId column = j.id("smooth_sandstone"), stone = j.id("cut_sandstone"), lamp = j.id("sea_lantern"), step = j.id("polished_andesite"), half_step = j.id(slab("polished_andesite"));
    each_column(j.world, t.c, 80, [&](int x, int z) {
        const double u = t.u(x, z), out = t.v(x, z) * street - f.half_v;
        constexpr int kFloor = 5;
        const int ground = ground_y(j.tile, x, z), owner = j.field.owner(x, z);
        if (std::abs(u) > kHalf || out < -3 || (owner != -1 && j.tile.buildings[static_cast<std::size_t>(owner)].name != j.b.name)) {
            return;
        }
        if (out < 0) {
            for (int h = kFloor + 1; std::abs(u) < 1.6 && h < kFloor + 6; ++h) {
                j.world.set(x, j.base + h, z, air);  // the great door
            }
            return;
        }
        const int halves = out <= kDeep ? kFloor * 2 : kFloor * 2 - static_cast<int>(out - kDeep);
        if (out > kDeep && (j.base * 2 + halves <= ground * 2 || j.field.street(x, z) < 1)) {
            return;
        }
        const bool cheek = std::abs(u) > kHalf - 1.2;
        for (int y = ground; y <= j.base + (out > kDeep ? kFloor + 5 : kFloor); ++y) {
            const int h = y - j.base;
            j.world.set(x, y, z, h * 2 <= halves || (cheek && h * 2 <= halves + 1) ? step : h * 2 == halves + 1 ? half_step : air);
        }
        if (out > kDeep) {
            return;
        }
        const double nearest = std::abs(std::remainder(u, kApart));
        for (int y = j.base + kFloor + 1; y <= j.base + kTop; ++y) {
            const int h = y - j.base;
            const bool pillar = out > kDeep - 1.8 && nearest < 0.95;
            j.world.set(x, y, z, h >= kBeam ? (h == kBeam && out < 2 && nearest > 1.6 ? lamp : stone) : pillar ? column : air);
        }
    });
}

bool is_fed_square(std::string_view name) {
    return name.contains("Fed Square") || name.contains("Ian Potter Centre") || name == "ACMI" || name == "SBS" || name == "East Shard" || name.contains("Alfred Deakin Buildi") || name == "Birrarung Building" || name == "Federation Square";
}

}  // namespace

void dress_landmark(Job& j) {
    if (is_flinders(j.b)) {
        dress_flinders(j);
        return;
    }
    dress_town_landmark(j);
    const std::string_view name = j.b.name;
    Look& l = j.look;
    if (is_arts_centre(j)) {
        classical(l, "smooth_sandstone", "cut_sandstone", "smooth_quartz");
        l.windows = Windows::bands, l.bay = 6, l.wide = 5, l.pilasters = false;
        l.use_ground = Use::lobby, l.use_upper = Use::office;
        return;
    }
    if (name.empty()) {
        return;
    }
    if (const Cathedral* c = cathedral_of(j.b)) {
        dress_cathedral(j, *c);
    } else if (is_fed_square(name)) {
        // Its walls are a puzzle of triangles in sandstone, zinc and glass.
        plain(l);
        l.style = Style::civic, l.windows = Windows::triangles, l.parapet = false;
        l.trim = "gray_concrete", l.plinth = "red_sandstone", l.roof = "gray_concrete", l.glass = "light_gray_stained_glass";
        l.use_ground = Use::lobby, l.use_upper = Use::office, l.storey = 5, l.ground = 6;
    } else if (name == "Eureka Tower") {
        // Blue glass with white lines; the highest storeys are plated with gold.
        curtain(l, "light_blue_stained_glass", "white_concrete", "white_concrete", 5);
        l.use_upper = Use::flats;
    } else if (name == "Melbourne Central office tower") {
        curtain(l, "gray_stained_glass", "black_concrete", "gray_concrete", 4);
    } else if (name == "Rialto Towers") {
        curtain(l, "blue_stained_glass", "cyan_terracotta", "gray_concrete", 4);
    } else if (name == "Australia 108") {
        curtain(l, "gray_stained_glass", "light_gray_concrete", "gray_concrete", 5);
        l.use_upper = Use::flats;
    } else if (name == "Prima Pearl Tower") {
        curtain(l, "light_gray_stained_glass", "white_concrete", "white_concrete", 4);
        l.use_upper = Use::flats;
    } else if (name == "120 Collins" || name == "101 Collins") {
        curtain(l, "gray_stained_glass", "polished_granite", "polished_granite", 3);
    } else if (name == "Parliament House" || name == "State Library Victoria" || name == "Melbourne Town Hall" || name == "Old Treasury Building") {
        classical(l, "smooth_sandstone", "cut_sandstone", "smooth_sandstone");
    } else if (name == "Shrine of Remembrance") {
        classical(l, "stone", "andesite", "polished_andesite");
        l.windows = Windows::none, l.use_ground = l.use_upper = Use::lobby;
    } else if (name == "Melbourne's GPO" || name == "Princess Theatre" || name == "Royal Exhibition Building" || name == "Windsor Hotel") {
        classical(l, "white_terracotta", "calcite", "smooth_quartz");
    } else if (name == "Manchester Unity Building" || name == "Nicholas Building" || name == "Forum Melbourne") {
        classical(l, "smooth_sandstone", "white_terracotta", "smooth_quartz");
        l.windows = Windows::grid, l.bay = 4;
    } else if (name == "Crown Melbourne") {
        curtain(l, "gray_stained_glass", "smooth_sandstone", "smooth_sandstone", 5);
        l.use_upper = Use::hotel;
    } else if (name == "Margaret Court Arena" || name == "John Cain Arena") {
        // Under the first name the survey has Rod Laver Arena too: one roof over glass and white steel.
        curtain(l, "light_blue_stained_glass", "white_concrete", "white_concrete", 6);
        l.style = Style::civic, l.roof = "white_concrete", l.use_ground = l.use_upper = Use::lobby;
    } else if (name == "Meat and Fish Hall") {
        classical(l, "bricks", "granite", "smooth_sandstone");
        l.use_ground = Use::shops, l.roof_kind = RoofKind::hipped, l.parapet = false, l.roof = "light_gray_concrete";
    } else if (name == "Young & Jacksons") {
        classical(l, "white_terracotta", "smooth_sandstone", "smooth_sandstone");
        l.use_ground = Use::shops, l.shops = true, l.veranda = false, l.cornice = true;
    } else if (name == "Hamer Hall") {
        classical(l, "cut_sandstone", "smooth_sandstone", "smooth_sandstone");
        l.windows = Windows::none, l.pilasters = false;
        if (j.lowest == 0) {
            curtain(l, "gray_stained_glass", "smooth_sandstone", "cut_sandstone", 4);  // the foyer looks out on the river
            l.use_ground = l.use_upper = Use::lobby;
        }
    } else if (name == "Palais Theatre") {
        classical(l, "smooth_sandstone", "white_terracotta", "smooth_quartz");
        l.windows = Windows::none, l.roof_kind = RoofKind::flat;
    } else if (name == "NGV International") {
        classical(l, "deepslate_bricks", "polished_deepslate", "polished_deepslate");
        l.windows = Windows::none, l.pilasters = l.cornice = l.bands = false;
    }
}

bool build_landmark(Job& j) {
    if (is_flinders(j.b)) {
        return build_flinders_dome(j);
    }
    if (const Cathedral* c = cathedral_of(j.b)) {
        return build_cathedral_tower(j, *c);
    }
    if (build_carousel(j) || build_southern_cross(j) || build_market_sheds(j) || build_stadium(j) || build_town_landmark(j)) {
        return true;
    }
    const Frame whole = frame_of(j.b.outline);
    const Point middle{whole.cx, whole.cz};
    if (is_arts_centre(j) && j.lowest >= 30) {
        if (j.lowest > 40) {
            // 162 m over the street with a mast of 10 m on it: the Arts Centre's own release of 1 October 2024.
            constexpr int kSkirtFrom = 30, kTrueHeight = 162, kMast = 10;
            rod(j.world, middle, j.base + kTrueHeight, kMast);
            steel_net(j.world, middle, 17, 3.4, j.base + kSkirtFrom, kTrueHeight - kSkirtFrom);
        }
        return true;
    }
    if (j.b.name == "Shrine of Remembrance" && j.lowest >= 26) {
        // The stepped pyramid over the sanctuary.
        spire(j.world, {middle, whole.ux, whole.uz}, whole.half_u + 0.5, j.base + j.lowest - 1, j.high - j.lowest + 1, false, "polished_andesite", "polished_diorite");
        return true;
    }
    if (j.b.name == "Royal Exhibition Building" && j.lowest >= 26 && j.high > 50) {
        const double radius = std::sqrt(j.shape.area / 3.1416);
        const int foot = j.base + j.lowest - 1, tall = j.high - j.lowest;
        const int walls = tall * 4 / 10, bow = tall * 4 / 10;
        drum(j.world, middle, radius, foot, walls, "white_terracotta", "smooth_quartz", "light_blue_stained_glass", 16);
        dome(j.world, middle, radius - 0.5, foot + walls, bow, "light_gray_concrete", "white_concrete", 8);
        drum(j.world, middle, 2.4, foot + walls + bow - 1, tall - walls - bow - 1, "smooth_quartz", "smooth_quartz", "glass", 6);
        dome(j.world, middle, 2.4, foot + tall - 2, 2, "light_gray_concrete", "light_gray_concrete", 4);
        rod(j.world, middle, foot + tall, 4);
        return true;
    }
    if (j.b.name == "State Library Victoria" && j.lowest >= 22 && j.high >= 30) {
        // The reading room's dome, and the lantern on it, which is measured as a part of its own.
        const Frame f = frame_of(j.b.outline);
        const double radius = std::sqrt(j.shape.area / 3.1416);
        if (j.lowest < 25) {
            drum(j.world, {f.cx, f.cz}, radius, j.base + j.lowest - 1, 4, "smooth_sandstone", "smooth_sandstone", "gray_stained_glass", 32);
            dome(j.world, {f.cx, f.cz}, radius - 1, j.base + j.lowest + 3, 14, "light_gray_concrete", "white_concrete", 16);
        } else {
            drum(j.world, {f.cx, f.cz}, radius - 1, j.base + 38, j.high - 40, "white_concrete", "white_concrete", "glass", 8);
            dome(j.world, {f.cx, f.cz}, radius - 1, j.base + j.high - 2, 2, "light_gray_concrete", "light_gray_concrete", 8);
        }
        return true;
    }
    return false;
}

void crown_landmark(Job& j) {
    if (is_flinders(j.b)) {
        crown_flinders(j);
        return;
    }
    crown_arena(j);
    crown_palais(j);
    crown_corner_pub(j);
    crown_ghost_train(j);
    crown_southbank(j);
    crown_town_landmark(j);
    if (j.b.name == "St Paul's Cathedral" && j.lowest < 30) {
        finish_st_pauls(j);
    }
    // The survey from the air missed masts. Heights with them: 120 Collins Street 265 m (roof 220), Melbourne Central Tower
    // 246 m (roof 210), both from en.wikipedia.org; other lists say up to 267 m for the first.
    struct Mast {
        std::string_view name;
        int above, true_height;  // the part whose top lies above the first height carries it
        double apart;            // above 0: two masts, this far from the middle
    };
    static constexpr std::array kMasts{Mast{"120 Collins", 216, 265, 0}, Mast{"Melbourne Central office tower", 210, 246, 6}};
    for (const Mast& m : kMasts) {
        if (j.b.name == m.name && j.high >= m.above) {
            const Frame at = frame_of(j.b.outline);
            for (const double side : m.apart > 0 ? std::vector{-m.apart, m.apart} : std::vector{0.0}) {
                spire(j.world, {{at.x(side, 0), at.z(side, 0)}, at.ux, at.uz}, m.apart > 0 ? 1.1 : 1.6, j.base + j.high, m.true_height - j.high, false, "light_gray_concrete", "white_concrete");
            }
        }
    }
    const Frame f = frame_of(j.b.outline);
    const Turned t{{f.cx, f.cz}, f.ux, f.uz};
    const int top = j.base + j.high;
    if ((j.b.name == "Melbourne's GPO" && j.high > 45) || (j.b.name == "Melbourne Town Hall" && j.high > 31 && j.shape.area < 60)) {
        // Clock towers; the survey gives their walls, the caps are drawn here.
        const double half = std::sqrt(j.shape.area) / 2;
        clocks(j.world, t, half, top - 4);
        spire(j.world, t, half, top, 7, false, "deepslate_tiles", "polished_deepslate");
        rod(j.world, t.c, top + 7, 3);
    }
    if (j.b.name == "Shrine of Remembrance" && j.lowest == 0) {
        grand_steps(j, 9, 20, "stone");
    }
    if (j.b.name == "Parliament House" && j.lowest == 17 && j.shape.area > 3000) {
        parliament_front(j);
    }
    if (j.b.name == "Shrine of Remembrance" && j.lowest > 4 && j.lowest < 12) {
        shrine_porticoes(j);
    }
    if (j.b.name == "Eureka Tower" && j.high > 260) {
        constexpr int kGoldFrom = 262;
        const BlockId pane = j.id("light_blue_stained_glass"), gold_pane = j.id("yellow_stained_glass"), gold = j.id("gold_block");
        for (const WallSpot& s : j.shape.walls) {
            for (int h = std::max(kGoldFrom, j.lowest + 1); h <= j.high; ++h) {
                if (const BlockId here = j.world.get(s.x, j.base + h, s.z); here != air) {
                    j.world.set(s.x, j.base + h, s.z, here == pane ? gold_pane : gold);
                }
            }
        }
    }
    if (j.b.name == "Princess Theatre" && j.lowest >= 21) {
        // Three domes in a row over the front, the middle one the largest.
        for (const int place : {-1, 0, 1}) {
            const Point c{f.x(place * 7.5, 0), f.z(place * 7.5, 0)};
            const int rise = place == 0 ? 7 : 5;
            dome(j.world, c, place == 0 ? 4.5 : 3.5, top, rise, "light_gray_concrete", "white_concrete", 8);
            rod(j.world, c, top + rise, 3);
        }
    }
    if (j.b.name == "Australia 108" && j.lowest > 30 && j.high < 230) {
        // The golden star breaks out of the tower below the sky lounge.
        const BlockId gold = j.id("gold_block");
        constexpr int kLow = 205, kHigh = 218;
        for (const WallSpot& s : j.shape.walls) {
            for (int h = kLow; h < kHigh; ++h) {
                const double bulge = 1 - std::abs(2.0 * h - kLow - kHigh) / (kHigh - kLow);
                for (int n = 1; n <= 1 + static_cast<int>(2.6 * bulge); ++n) {
                    j.jut(s.x + n * dx(s.out), h, s.z + n * dz(s.out), gold);
                }
            }
        }
    }
}

}  // namespace real::built

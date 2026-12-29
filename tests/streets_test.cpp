// The real streets: connected and drivable, junctions without gaps, the same from both sides of a border, water that stays
// where it is, and nowhere a step that people cannot take. Runs on a small map made by hand, and on true tiles if there are any.
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <memory>
#include <map>
#include <numbers>
#include <print>
#include <queue>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "check.hpp"
#include "real/ground.hpp"
#include "real/lanes.hpp"
#include "real/region.hpp"
#include "real/span.hpp"
#include "real/spans.hpp"
#include "real/streets.hpp"

using namespace real;

namespace {

constexpr int kEdge = region_size;

std::filesystem::path tiles_folder = std::filesystem::path(PROJECT_DIR) / "data/tiles";

std::unique_ptr<World> build(const Tile& tile, const TileLines& lines = {});
void water_is_closed(const World& world);

Metres turned(double along, double across, double degrees, Metres middle) {
    const double a = degrees * std::numbers::pi / 180;
    return {middle.x + along * std::cos(a) - across * std::sin(a), middle.z + along * std::sin(a) + across * std::cos(a)};
}

// Two streets that cross at `degrees`, trams in one of them, a river with a bridge, a park, a motorway over a street, and a
// tunnel. Everything lies round the border between regions 0,0 and 1,0.
Tile small_map(int region_x, double degrees) {
    Tile t;
    t.region_x = region_x;
    const int x0 = region_x * region_size - kMargin, z0 = -kMargin;
    for (int z = z0; z < z0 + kTileSide; ++z) {
        for (int x = x0; x < x0 + kTileSide; ++x) {
            t.land.push_back(static_cast<float>(12 + 6 * std::sin(x / 90.0) + 4 * std::cos(z / 70.0)));
        }
    }
    const Metres middle{kEdge - 20.0, 200};
    const auto land = [](Metres p) { return static_cast<float>(12 + 6 * std::sin(p.x / 90.0) + 4 * std::cos(p.z / 70.0)); };
    std::int64_t id = 100;
    const auto way = [&](WayKind kind, Line points, std::vector<std::int64_t> nodes, float width, std::string name) -> Way& {
        Way w;
        w.id = ++id;
        w.kind = kind;
        for (const Metres p : points) {
            w.ground.push_back(land(p));
        }
        w.points = std::move(points);
        w.nodes = std::move(nodes);
        w.width = width;
        w.name = std::move(name);
        w.lanes = w.lanes_back = 1;
        t.ways.push_back(std::move(w));
        return t.ways.back();
    };
    const auto on = [&](double along, double across) { return turned(along, across, degrees, middle); };
    way(WayKind::secondary, {on(-150, 0), on(0, 0), on(150, 0)}, {1, 2, 3}, 14, "Long Street").tram_inside = true;
    way(WayKind::residential, {on(0, -120), on(0, 0)}, {4, 2}, 7, "Short Street");
    way(WayKind::tertiary, {on(0, 0), on(0, 90)}, {2, 5}, 10, "Bridge Street");
    Way& bridge = way(WayKind::tertiary, {on(0, 90), on(0, 150)}, {5, 6}, 10, "Bridge Street");
    bridge.bridge = true;
    bridge.layer = 1;
    way(WayKind::tertiary, {on(0, 150), on(0, 230)}, {6, 7}, 10, "Bridge Street");
    for (const double side : {-1.6, 1.6}) {
        Way& tram = way(WayKind::tram, side < 0 ? Line{on(-150, side), on(150, side)} : Line{on(150, side), on(-150, side)}, {side < 0 ? 20 : 22, side < 0 ? 21 : 23}, 2.9f, "");
        tram.one_way = true;
    }
    way(WayKind::residential, {on(-100, 0), on(-100, 80)}, {8, 9}, 7, "Side Street");
    t.ways.front().points = {on(-150, 0), on(-100, 0), on(0, 0), on(150, 0)};
    t.ways.front().nodes = {1, 8, 2, 3};
    t.ways.front().ground = {land(on(-150, 0)), land(on(-100, 0)), land(on(0, 0)), land(on(150, 0))};
    // A motorway crosses Short Street on a bridge.
    way(WayKind::motorway, {on(-200, -90), on(-40, -90)}, {30, 31}, 11, "").one_way = true;
    Way& over = way(WayKind::motorway, {on(-40, -90), on(40, -90)}, {31, 32}, 11, "");
    over.one_way = over.bridge = true;
    over.layer = 1;
    way(WayKind::motorway, {on(40, -90), on(200, -90)}, {32, 33}, 11, "").one_way = true;
    Area river;
    river.id = 1;
    river.kind = AreaKind::river;
    river.outline.outer = {on(-240, 102), on(240, 102), on(240, 138), on(-240, 138)};
    river.level = 3;
    Area park;
    park.id = 2;
    park.kind = AreaKind::park;
    park.outline.outer = {on(20, 20), on(130, 20), on(130, 80), on(20, 80)};
    t.areas = {park, river};
    Spot lights;
    lights.id = 1;
    lights.kind = SpotKind::signals;
    lights.at = middle;
    t.spots.push_back(lights);
    return t;
}

// A power line and a paddock fence across the same border.
TileLines small_lines(int region_x) {
    TileLines lines;
    lines.region_x = region_x;
    const auto add = [&](LineKind kind, Line points) {
        MapLine line;
        line.id = static_cast<std::int64_t>(lines.lines.size()) + 1;
        line.kind = kind;
        for (const Metres p : points) {
            line.ground.push_back(static_cast<float>(12 + 6 * std::sin(p.x / 90.0) + 4 * std::cos(p.z / 70.0)));
        }
        line.points = std::move(points);
        lines.lines.push_back(std::move(line));
    };
    add(LineKind::power_line, {{100, 420}, {430, 400}, {760, 440}, {1000, 440}});
    add(LineKind::street_power_line, {{400, 470}, {620, 470}});
    add(LineKind::fence, {{440, 480}, {600, 480}});
    return lines;
}

// A reservoir behind a wall whose ends climb the banks, the outline of a dam of earth, and a cliff twelve blocks high.
void dams_and_cliffs_stand() {
    constexpr int kWall = 100, kCliff = 300, kLow = 10, kHigh = 22, kWater = 14;
    const auto land = [](double x, double z) {
        const double bank = std::max({0.0, (120 - x) / 4, (x - 240) / 4});
        return static_cast<float>(z >= kCliff ? kHigh : z < 200 ? kLow + bank : kLow);
    };
    Tile tile;
    for (int z = -kMargin; z < kTileSide - kMargin; ++z) {
        for (int x = -kMargin; x < kTileSide - kMargin; ++x) {
            tile.land.push_back(land(x, z));
        }
    }
    Area water;
    water.id = 1;
    water.kind = AreaKind::lake;
    water.outline.outer = {{106, 40}, {254, 40}, {254, kWall}, {106, kWall}};
    water.level = kWater;
    tile.areas = {water};
    TileLines lines;
    const auto add = [&](LineKind kind, Line points) {
        MapLine line;
        line.id = static_cast<std::int64_t>(lines.lines.size()) + 1;
        line.kind = kind;
        for (const Metres p : points) {
            line.ground.push_back(land(p.x, p.z));
        }
        line.points = std::move(points);
        lines.lines.push_back(std::move(line));
    };
    add(LineKind::dam_wall, {{60, kWall}, {130, kWall}, {180, kWall}, {230, kWall}, {300, kWall}});
    add(LineKind::dam_wall, {{350, 150}, {420, 150}, {420, 190}, {350, 190}, {350, 150}});
    add(LineKind::cliff, {{450, kCliff}, {60, kCliff}});
    const auto world = build(tile, lines);
    const Survey s = survey(tile);
    const Ground g = shape_ground(s);
    const auto is = [&](int x, int y, int z, std::string_view word) { return world->state(world->get(x, y, z)).contains(word); };
    const auto wall_at = [&](int x, int y, int z) { return is(x, y, z, "light_gray_concrete") || is(x, y, z, "andesite"); };
    int low = 0, high = 0, open = 0;
    for (int x = 130; x <= 230; ++x) {
        int top = kSea + kWater + 12;
        while (top > kSea && !wall_at(x, top, kWall)) {
            --top;
        }
        low += top < kSea + kWater + 1 ? 1 : 0;   // the water would run over it
        high += top > kSea + kWater + 3 ? 1 : 0;  // the banks at its ends are far higher
        for (int y = g.y_on(x, kWall + 1); y <= top; ++y) {
            open += wall_at(x, y, kWall) ? 0 : 1;
        }
    }
    int on_earth = 0;
    for (int x = 345; x <= 425; ++x) {
        for (int z = 145; z <= 195; ++z) {
            for (int y = kSea + kLow; y < kSea + kLow + 60; ++y) {
                on_earth += is(x, y, z, "concrete") ? 1 : 0;
            }
        }
    }
    int soft = 0;
    for (int x = 100; x <= 400; ++x) {
        for (int y = kSea + kLow + 3; y < kSea + kHigh - 1; ++y) {
            for (int z = kCliff - 3; z <= kCliff + 3; ++z) {
                const bool bare = world->get(x, y, z) != air && world->get(x, y, z - 1) == air;
                soft += bare && !is(x, y, z, "stone") && !is(x, y, z, "andesite") && !is(x, y, z, "tuff") ? 1 : 0;
            }
        }
    }
    std::println("dam: {} places too low, {} too high, {} holes, {} blocks on the dam of earth; cliff: {} blocks of soil", low, high, open, on_earth, soft);
    CHECK(low == 0);
    CHECK(high == 0);
    CHECK(open == 0);
    CHECK(on_earth == 0);
    CHECK(soft == 0);
    water_is_closed(*world);
}

// A coal pit whose floor lies far below the sea is dry, but for the lake in it, whose level is below the sea's too.
void pits_are_dry() {
    constexpr int kFloor = -40, kDeepest = -44, kLake = -41;  // no pit in the tiles is deeper
    Tile tile;
    for (int z = -kMargin; z < kTileSide - kMargin; ++z) {
        for (int x = -kMargin; x < kTileSide - kMargin; ++x) {
            // Its sides slope down over 120 blocks; the lake lies in the deepest part.
            const double off = std::hypot(x - 256, z - 256);
            tile.land.push_back(static_cast<float>(off < 40 ? kDeepest : std::min(30.0, kFloor + std::max(0.0, off - 100) * 0.6)));
        }
    }
    Area pit;
    pit.id = 1;
    pit.kind = AreaKind::quarry;
    pit.outline.outer = {{30, 30}, {480, 30}, {480, 480}, {30, 480}};
    Area lake;
    lake.id = 2;
    lake.kind = AreaKind::lake;
    lake.outline.outer = {{230, 230}, {282, 230}, {282, 282}, {230, 282}};
    lake.level = kLake;
    tile.areas = {pit, lake};
    const auto world = build(tile);
    int wet = 0, high = 0, filled = 0;
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const bool in_lake = x >= 229 && x <= 282 && z >= 229 && z <= 282;
            for (int y = world->bottom(); y < world->top(); ++y) {
                if (world->state(world->get(x, y, z)).starts_with("minecraft:water[")) {
                    wet += in_lake ? 0 : 1;
                    high += y > kSea + kLake ? 1 : 0;
                    ++filled;
                }
            }
        }
    }
    std::println("pit: floor of the world {}, {} blocks of water outside the lake, {} above its level, {} in all", world->bottom(), wet, high, filled);
    CHECK(wet == 0);
    CHECK(high == 0);
    CHECK(filled > 0);
    CHECK(world->bottom() < kSea + kDeepest);
    water_is_closed(*world);
}

// Dartmouth Dam, piled up from rock: the lake reaches almost to its crest on one side, and on the other a bank slopes down to the
// river. Nowhere does a wall stand on it.
void high_dam_is_a_bank(const std::filesystem::path& tiles) {
    constexpr int kRegionX = 405, kRegionZ = -327, kAcross = -167394, kLake = 207640, kDown = 207380;
    if (!has_tile(tiles, kRegionX, kRegionZ)) {
        return;
    }
    const Tile tile = load_tile(tiles, kRegionX, kRegionZ);
    const TileLines lines = load_lines(tiles, kRegionX, kRegionZ);
    if (lines.empty()) {
        return;
    }
    const auto world = build(tile, lines);
    const auto top = [&](int x) {
        int y = world->top() - 1;
        while (y > world->bottom()) {
            const std::string_view state = world->state(world->get(x, y, kAcross));
            // Lamps and plants stand on the ground, they are not it.
            if (state.contains("water[") || state.contains("stone") || state.contains("andesite") || state.contains("concrete") || state.contains("grass_block") || state.contains("dirt")) {
                break;
            }
            --y;
        }
        return y;
    };
    int crest = world->bottom(), at = kLake, steepest = 0, rock = 0;
    for (int x = kDown; x < kLake; ++x) {
        if (top(x) > crest) {
            crest = top(x);
            at = x;
        }
        steepest = std::max(steepest, std::abs(top(x + 1) - top(x)));
        const std::string_view state = world->state(world->get(x, top(x), kAcross));
        rock += state.contains("stone") || state.contains("andesite") ? 1 : 0;
    }
    const bool lake = world->state(world->get(kLake, top(kLake), kAcross)).contains("water[");
    std::println("Dartmouth Dam: crest {} at {}, lake {} at {}, foot {}, steepest step {}, {} columns of rock", crest, at, top(kLake), kLake, top(kDown), steepest, rock);
    CHECK(lake);
    CHECK(crest > top(kLake) && crest - top(kLake) < 20);
    CHECK(crest - top(kDown) > 60);
    CHECK(steepest <= 3);
    CHECK(rock > (kLake - kDown) / 2);
}

// The wires of the trams, which are no blocks: every holder begins at a pole that stands there, contact wires go on from one to the
// next, high enough for a tram, and none runs through anything.
void tram_wires_hang_free(const World& world, const Survey& s, const Ground& g) {
    const std::vector<WireSpan> spans = tram_wires(s, g), again = tram_wires(s, g);
    CHECK(std::ranges::equal(spans, again, [](const WireSpan& a, const WireSpan& b) { return a.x0 == b.x0 && a.y0 == b.y0 && a.z0 == b.z0 && a.x1 == b.x1 && a.y1 == b.y1 && a.z1 == b.z1 && a.kind == b.kind; }));
    const auto state_at = [&](double x, double y, double z) -> std::string_view {
        const int bx = column(x), by = column(y), bz = column(z);
        return world.inside(bx, by, bz) ? std::string_view(world.state(world.get(bx, by, bz))) : std::string_view("outside");
    };
    int contacts = 0, holders = 0, unheld = 0, hits = 0, low = 0, blocks = 0;
    std::map<std::string, int> hit;
    for (const WireSpan& w : spans) {
        const bool contact = w.kind == SpanKind::contact;
        ++(contact ? contacts : holders);
        if (const std::string_view pole = state_at(w.x0, w.y0, w.z0); !contact && pole != "outside" && !pole.contains("iron_bars")) {
            ++unheld;
        }
        const double length = std::hypot(w.x1 - w.x0, w.y1 - w.y0, w.z1 - w.z0);
        constexpr double kStride = 0.25, kPole = 1;
        for (double d = contact ? 0 : kPole; d <= length; d += kStride) {
            const double t = d / length, x = std::lerp(w.x0, w.x1, t), y = std::lerp(w.y0, w.y1, t), z = std::lerp(w.z0, w.z1, t);
            const std::string_view there = state_at(x, y, z);
            if (there != "outside" && there != "minecraft:air") {
                ++hits;
                if (++hit[std::string(there.substr(0, there.find('[')))] == 1) {
                    std::println("  a wire of a tram runs through {} at {:.0f} {:.0f} {:.0f}", there, x, y, z);
                }
            }
            // A tram of 3.3 blocks, and room for its pantograph, between the wire and what lies below.
            constexpr double kTram = 3.7;
            for (int by = column(y) - 1; contact && by >= column(y) - 5; --by) {
                if (const std::string_view under = state_at(x, by, z); under != "outside" && under != "minecraft:air") {
                    const double top = by + (under.contains("_slab[type=bottom") ? 0.5 : 1);
                    low += y - top < kTram ? 1 : 0;
                    break;
                }
            }
        }
    }
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            const Near* tram = s.storeys.at(0).find(Sort::tram, x, z);
            for (int y = world.bottom(); y < world.top() && tram != nullptr && tram->out <= 0 && g.cover.at(x, z) == Cover::tram; ++y) {
                blocks += y > g.y_on(x, z) && y < g.y_on(x, z) + 9 && world.state(world.get(x, y, z)).starts_with("minecraft:tripwire[") ? 1 : 0;
            }
        }
    }
    std::println("  {} contact wires and {} holders of trams: {} without a pole, {} places run through something, {} too low, {} blocks of wire left", contacts, holders, unheld, hits, low, blocks);
    CHECK(unheld == 0);
    CHECK(hits == 0);
    CHECK(low == 0);
}

// A tram fits through everywhere: nothing stands in the way of its body, on any track.
void trams_run_free(const World& world, const Survey& s, const Ground& g) {
    constexpr float kHalf = 0.85f;
    constexpr int kHigh = 4;  // from the rails to its roof
    int places = 0, blocked = 0;
    std::map<std::string, int> what;
    for (const Course& c : s.courses) {
        for (float at = 0; c.way->kind == WayKind::tram && c.storey == 0 && at <= c.length(); at += 1) {
            const Metres p = c.at(at).at, ahead = c.ahead(at);
            if (!world.inside(column(p.x), world.bottom(), column(p.z))) {
                continue;
            }
            ++places;
            bool free = true;
            for (const float side : {-kHalf, 0.f, kHalf}) {
                const int x = column(p.x - ahead.z * side), z = column(p.z + ahead.x * side);
                // From the block above the rails on; a kerb of half a block passes below the body.
                // Where a bridge begins the ground of the map may already lie below its deck: the tram drives at the height of its track.
                const int land = g.y_on(column(p.x), column(p.z)), own = kSea + column(s.land.near(column(p.x), column(p.z)) + c.at(at).raise);
                const int rails = own > land + 2 ? own : land;
                for (int y = rails + 1; y < rails + kHigh && free && world.inside(x, y, z); ++y) {
                    if (const std::string_view there = world.state(world.get(x, y, z)); there != "minecraft:air") {
                        free = false;
                        if (++what[std::string(there.substr(0, there.find('[')))] <= 2) {
                            std::println("  a tram meets {} at {} {} {}", there.substr(0, there.find('[')), x, y, z);
                        }
                    }
                }
            }
            blocked += free ? 0 : 1;
        }
    }
    std::println("  {} places on tram tracks, {} blocked", places, blocked);
    CHECK(blocked == 0);
}

// No wire is missing at a border and none is there twice.
void tram_wires_meet(const Tile& a, const Tile& b) {
    const Survey sa = survey(a), sb = survey(b);
    std::vector<WireSpan> all = tram_wires(sa, shape_ground(sa));
    const std::vector<WireSpan> more = tram_wires(sb, shape_ground(sb));
    all.insert(all.end(), more.begin(), more.end());
    int twice = 0, open = 0;
    const auto same = [](double x0, double y0, double z0, double x1, double y1, double z1, double off) { return std::hypot(x1 - x0, y1 - y0, z1 - z0) < off; };
    constexpr double kTwice = 0.1, kJoined = 0.6;  // two tracks that part at a switch lie close together for a while
    const bool beside = a.region_x != b.region_x;
    const double border = region_size * static_cast<double>(beside ? std::max(a.region_x, b.region_x) : std::max(a.region_z, b.region_z));
    for (std::size_t i = 0; i < all.size(); ++i) {
        const WireSpan& w = all[i];
        for (std::size_t k = i + 1; k < all.size(); ++k) {
            twice += w.kind == all[k].kind && same(w.x0, w.y0, w.z0, all[k].x0, all[k].y0, all[k].z0, kTwice) && same(w.x1, w.y1, w.z1, all[k].x1, all[k].y1, all[k].z1, kTwice) ? 1 : 0;
        }
        // One that reaches over the border goes on there.
        const double from = (beside ? w.x0 : w.z0) - border, to = (beside ? w.x1 : w.z1) - border;
        if (w.kind == SpanKind::contact && from * to < 0) {
            const bool on = std::ranges::any_of(all, [&](const WireSpan& o) { return &o != &w && o.kind == SpanKind::contact && (same(w.x1, w.y1, w.z1, o.x0, o.y0, o.z0, kJoined) || same(w.x0, w.y0, w.z0, o.x1, o.y1, o.z1, kJoined)); });
            open += on ? 0 : 1;
        }
    }
    std::println("  wires of trams at the border: {} twice, {} that do not go on", twice, open);
    CHECK(twice == 0);
    CHECK(open == 0);
}

// The game joins a wire to every wire beside it as soon as anything next to it changes. So each must be joined like that already.
void wires_are_settled(const World& world) {
    int wires = 0, loose = 0;
    const auto is_wire = [&](int x, int y, int z) { return world.state(world.get(x, y, z)).starts_with("minecraft:tripwire["); };
    for (int z = world.z0() + 1; z < world.z0() + region_size - 1; ++z) {
        for (int x = world.x0() + 1; x < world.x0() + region_size - 1; ++x) {
            for (int y = world.bottom(); y < world.top(); ++y) {
                if (!is_wire(x, y, z)) {
                    continue;
                }
                ++wires;
                for (const Dir d : all_dirs) {
                    const bool arm = world.state(world.get(x, y, z)).contains(std::string(name_of(d)) + "=true");
                    if (arm != is_wire(x + dx(d), y, z + dz(d)) && ++loose <= 3) {
                        std::println("  the wire at {} {} {} would change towards {}", x, y, z, name_of(d));
                    }
                }
            }
        }
    }
    std::println("  {} blocks of wire, {} arms the game would change", wires, loose);
    CHECK(loose == 0);
}

// The fence stands on both sides of the border, and every wire that reaches it goes on at the same height or one block off.
void lines_agree(const World& west, const World& east) {
    const auto has = [](const World& w, int x, int y, int z, std::string_view word) { return w.state(w.get(x, y, z)).contains(word); };
    int wires = 0, broken = 0, fence = 0;
    for (int z = 0; z < region_size; ++z) {
        for (int y = west.bottom() + 1; y + 1 < std::min(west.top(), east.top()); ++y) {
            fence += has(west, kEdge - 1, y, z, "_fence") && has(east, kEdge, y, z, "_fence") ? 1 : 0;
            if (y > kSea + 12 && has(west, kEdge - 1, y, z, "tripwire")) {
                ++wires;
                bool goes_on = false;
                for (const int up : {-1, 0, 1}) {
                    goes_on = goes_on || has(east, kEdge, y + up, z, "tripwire");
                }
                // A slanted wire may take its sideways step just at the border.
                broken += goes_on || !has(west, kEdge - 1, y, z, "east=true") ? 0 : 1;
            }
        }
    }
    std::println("  {} wires over the border, {} broken; fence {}", wires, broken, fence);
    CHECK(wires >= 5);  // three high ones and two along the street
    CHECK(broken == 0);
    CHECK(fence >= 1);
}

std::unique_ptr<World> build(const Tile& tile, const TileLines& lines) {
    const Span span = span_of(tile);
    auto world = std::make_unique<World>(tile.region_x, tile.region_z, span.bottom, span.top);
    build_real_region(*world, tile, lines);
    return world;
}

// Every stretch of road has a surface where the plan says so, which rises by less than a block from one block to the next, with
// room for a tram above it.
void drivable(const Tile& tile, const World& world, bool strict) {
    const StreetPlan plan(tile);
    int bad = 0, looked = 0, steps = 0, blocked = 0, rough = 0, tight = 0;
    std::map<std::int64_t, int> roughs;  // by way
    for (std::size_t w = 0; w < tile.ways.size(); ++w) {
        const Way& way = tile.ways[w];
        if (static_cast<int>(way.kind) > static_cast<int>(WayKind::residential) || (way.tunnel && way.layer >= 0)) {
            continue;
        }
        double before = -1000;
        for (const TrafficLane& lane : cross_section(way).lanes) {
            before = -1000;
            for (float s = 0; s <= plan.length(w); s += 1) {
                const Metres at = plan.place(w, s, lane.middle);
                const double y = plan.surface(w, s, lane.middle);
                const int x = static_cast<int>(std::floor(at.x)), z = static_cast<int>(std::floor(at.z));
                if (before > -999 && std::abs(y - before) > 1) {
                    ++steps;
                    if (steps <= 3) {
                        std::println("  step of {} at {:.0f} {:.0f} on {} ({})", y - before, at.x, at.z, way.name, way.id);
                    }
                }
                before = y;
                if (!world.inside(x, static_cast<int>(y), z)) {
                    continue;
                }
                ++looked;
                const int below = static_cast<int>(std::ceil(y)) - 1;  // the block whose top or half is the surface
                // Where two ways join, either of them may have rounded: half a block of difference is a kerb's worth.
                int top = below + 1;
                while (top > below - 1 && world.get(x, top, z) == air) {
                    --top;
                }
                const std::string& state = world.state(world.get(x, top, z));
                const double stands = top + (state.contains("_slab") ? 0.5 : 1);
                rough += stands != y ? 1 : 0;
                roughs[way.id] += stands != y ? 1 : 0;
                if ((state.starts_with("minecraft:water[") || std::abs(stands - y) > 0.5) && ++bad <= 5) {
                    std::println("  surface at {} instead of {} at {} {}: {} on {} ({}, kind {})", stands, y, x, z, state, way.name, way.id, static_cast<int>(way.kind));
                }
                for (int h = 1; h <= 4; ++h) {
                    if (const BlockId there = world.get(x, std::max(top, below) + h, z); there != air && ++blocked <= 5) {
                        std::println("  {} in the way at {} {} {} on {} ({})", world.state(there), x, below + h, z, way.name, way.id);
                        break;
                    }
                }
                // A car is wider than one block: nothing above the kerb's height reaches into its sides.
                for (const float side : {-0.9f, 0.9f}) {
                    const Metres beside = plan.place(w, s, lane.middle + side);
                    const int bx = column(beside.x), bz = column(beside.z);
                    const BlockId there = world.inside(bx, top + 2, bz) ? world.get(bx, top + 2, bz) : air;
                    if (there != air && ++tight <= 5) {
                        std::println("  {} scrapes a car at {} {} {} on {} ({})", world.state(there), bx, top + 2, bz, way.name, way.id);
                    }
                }
            }
        }
    }
    std::println("  {} times a car's side is scraped", tight);
    std::println("  {} places on lanes: {} without surface, {} half a block off, {} steps, {} blocked", looked, bad, rough, steps, blocked);
    // Where two carriageways part, one to dive into an underpass and one to stay up, they overlap for a few blocks at different
    // heights; the wheels of one of them are then up to a block off.
    const int allowed = strict ? 0 : looked / 200;
    for (const auto& [way, count] : roughs) {
        if (count > 15) {
            std::println("  {} of them on way {}", count, way);
        }
    }
    CHECK(rough <= looked / 50);
    CHECK(bad <= allowed);
    CHECK(steps <= allowed);
    CHECK(blocked <= allowed);
    CHECK(tight <= 2 * allowed);  // looked for on both sides
}

// Water never stands beside something it could run into.
void water_is_closed(const World& world) {
    std::vector<int> kind;  // 1: water, 2: open to it
    for (const std::string& state : world.palette().states()) {
        const bool plant = state.contains("short_grass") || state.contains("fern") || state.contains("dandelion") || state.contains("tulip");
        kind.push_back(state.starts_with("minecraft:water[") || state == "minecraft:water" ? 1 : state == "minecraft:air" || plant ? 2 : 0);
    }
    int leaks = 0;
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            for (int y = world.bottom() + 1; y < world.top(); ++y) {
                if (kind[world.get(x, y, z)] != 1) {
                    continue;
                }
                for (const auto& [ox, oy, oz] : {std::array{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}, {0, -1, 0}}) {
                    if (world.inside(x + ox, y + oy, z + oz) && kind[world.get(x + ox, y + oy, z + oz)] == 2 && ++leaks <= 3) {
                        std::println("  water runs out at {} {} {}", x, y, z);
                    }
                }
            }
        }
    }
    std::println("  {} leaks", leaks);
    CHECK(leaks == 0);
}

// The two regions agree about the columns on both sides of their border: neighbours differ by as much as a slope does.
void borders_agree(const Tile& a, const Tile& b) {
    const Survey sa = survey(a), sb = survey(b);
    const Ground ga = shape_ground(sa), gb = shape_ground(sb);
    const bool east = a.region_z == b.region_z;
    const int line = east ? b.region_x * region_size : b.region_z * region_size, from = east ? sa.z0 : sa.x0;
    int differ = 0;
    for (int i = from; i < from + region_size; ++i) {
        for (int off = -4; off < 4; ++off) {
            const int x = east ? line + off : i, z = east ? i : line + off;
            if ((ga.cover.at(x, z) != gb.cover.at(x, z) || ga.top.at(x, z) != gb.top.at(x, z)) && ++differ <= 3) {
                std::println("  at {} {}: cover {} {} height {} {}", x, z, static_cast<int>(ga.cover.at(x, z)), static_cast<int>(gb.cover.at(x, z)), ga.top.at(x, z), gb.top.at(x, z));
            }
        }
    }
    std::println("  {} of {} columns differ along the border", differ, region_size * 8);
    CHECK(differ == 0);
}

// Within a junction's outline everything near the node is roadway: no gap between the arms.
void junctions_are_whole(const Tile& tile) {
    const auto s = std::make_shared<const Survey>(survey(tile));
    const Ground g = shape_ground(*s);
    int holes = 0, seen = 0;
    for (const Junction& j : s->junctions) {
        const bool ground = std::ranges::all_of(j.arms, [&](const Arm& arm) { return s->courses[static_cast<std::size_t>(arm.course)].storey == 0; });
        const int x = column(j.at.x), z = column(j.at.z);
        if (!ground || !g.cover.has(x - 3, z - 3) || !g.cover.has(x + 3, z + 3)) {
            continue;
        }
        ++seen;
        for (const Arm& arm : j.arms) {
            const Course& c = s->courses[static_cast<std::size_t>(arm.course)];
            for (float off = 0; off <= arm.mouth + 2; off += 0.5f) {
                const float at = arm.s + static_cast<float>(arm.outward) * off;
                if (at < 0 || at > c.length()) {
                    break;
                }
                const Metres p = c.at(at).at;
                if (g.cover.has(column(p.x), column(p.z)) && g.cover.at(column(p.x), column(p.z)) != Cover::road && ++holes <= 3) {
                    std::println("  a hole at {:.0f} {:.0f}", p.x, p.z);
                }
            }
        }
    }
    std::println("  {} junctions, {} holes", seen, holes);
    CHECK(holes == 0);
}

// Everyone gets everywhere on foot, over bridges and through tunnels: climbing one block, dropping three. Whatever cannot be
// reached in one large piece fails, unless something real parts it from the rest.
// A piece that reaches the region's edge may be joined on the other side: then the neighbour's large piece must meet it there.
struct Walked {
    struct Large {
        int columns, x0, z0, x1, z1;
        int x, z;                           // one of its columns
        std::set<std::array<int, 3>> edge;  // its places at the region's edge, by the block underfoot
    };
    std::vector<Large> pieces;  // the largest first; small ones are left out
    int all = 0;
};
Walked walk(const World& world, const Ground& g) {
    enum Shape : char { nothing, low, whole, barrier };
    std::vector<Shape> shapes;
    for (const std::string& state : world.palette().states()) {
        const auto has = [&](std::string_view word) { return state.contains(word); };
        const bool thin = state == "minecraft:air" || has("short_grass") || has("minecraft:fern") || has("dandelion") || has("bluet") || has("daisy") || has("cornflower") || has("tulip") || has("_sign") || has("_fence_gate") || has("chain") || has("tripwire");
        shapes.push_back(thin ? nothing : has("minecraft:water[") || has("_wall") || has("_fence") || has("iron_bars") ? barrier : (has("_slab") && has("type=bottom")) || has("_stairs") ? low : whole);
    }
    const int high = world.top() - world.bottom();
    const auto index = [&](int x, int y, int z) { return (static_cast<std::size_t>(z - world.z0()) * region_size + static_cast<std::size_t>(x - world.x0())) * static_cast<std::size_t>(high) + static_cast<std::size_t>(y - world.bottom()); };
    const auto shape = [&](int x, int y, int z) { return shapes[world.get(x, y, z)]; };
    // A place to stand is named by the block underfoot.
    const auto stands = [&](int x, int y, int z) {
        const Shape s = shape(x, y, z);
        return (s == low || s == whole) && shape(x, y + 1, z) == nothing && shape(x, y + 2, z) == nothing;
    };
    const auto feet = [&](int x, int y, int z) { return 2 * y + (shape(x, y, z) == whole ? 2 : 1); };
    std::vector<int> piece(static_cast<std::size_t>(region_size) * region_size * static_cast<std::size_t>(high), -1);
    struct Piece {
        int number, columns, x, z;     // on the ground; one of its places
        int x0, z0, x1, z1;            // how far it reaches
        void take(int px, int pz) { ++columns, x0 = std::min(x0, px), x1 = std::max(x1, px), z0 = std::min(z0, pz), z1 = std::max(z1, pz); }
    };
    std::vector<Piece> pieces;
    int all = 0;
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            const int ground = kSea + Ground::floor_half(g.top.at(x, z) + 1);
            const Cover cover = g.cover.at(x, z);
            if (cover == Cover::water || cover == Cover::building || !stands(x, ground, z)) {
                continue;
            }
            ++all;
            int& known = piece[index(x, ground, z)];
            if (known >= 0) {
                pieces[static_cast<std::size_t>(known)].take(x, z);
                continue;
            }
            const int number = static_cast<int>(pieces.size());
            pieces.push_back({number, 1, x, z, x, z, x, z});
            known = number;
            std::queue<std::array<int, 3>> next;
            next.push({x, ground, z});
            while (!next.empty()) {
                const auto [px, py, pz] = next.front();
                next.pop();
                for (const Dir d : all_dirs) {
                    const int nx = px + dx(d), nz = pz + dz(d);
                    for (int ny = py + 1; ny >= py - 3; --ny) {
                        if (!world.inside(nx, ny, nz) || !world.inside(nx, ny + 2, nz) || !stands(nx, ny, nz) || piece[index(nx, ny, nz)] >= 0) {
                            continue;
                        }
                        const int rise = feet(nx, ny, nz) - feet(px, py, pz);
                        // Both ways count as one piece only where one can also climb back.
                        if (std::abs(rise) <= 2 && (rise <= 0 || shape(px, py + 3, pz) == nothing)) {
                            piece[index(nx, ny, nz)] = number;
                            next.push({nx, ny, nz});
                        }
                    }
                }
            }
        }
    }
    std::ranges::sort(pieces, [](const Piece& a, const Piece& b) { return a.columns > b.columns; });
    constexpr int kSmall = 600;  // a walled garden, a traffic island, a light well
    Walked walked;
    walked.all = all;
    for (std::size_t i = 0; i < pieces.size() && (i == 0 || pieces[i].columns >= kSmall); ++i) {
        const Piece& p = pieces[i];
        walked.pieces.push_back({p.columns, p.x0, p.z0, p.x1, p.z1, p.x, p.z, {}});
        for (int z = world.z0(); z < world.z0() + region_size; ++z) {
            const bool whole_row = z == world.z0() || z == world.z0() + region_size - 1;
            for (int x = world.x0(); x < world.x0() + region_size; x += whole_row ? 1 : region_size - 1) {
                for (int y = world.bottom(); y < world.top(); ++y) {
                    if (piece[index(x, y, z)] == p.number) {
                        walked.pieces.back().edge.insert({x, y, z});
                    }
                }
            }
        }
    }
    return walked;
}

// Columns of a region that something made stands on, lies on or crosses, as the map tells it.
Field<std::uint8_t> made_things(const Survey& s, const TileLines& lines) {
    Field<std::uint8_t> made(s.x0, s.z0, 0, 0);
    const auto mark = [&](Metres at, double reach) {
        for (int z = column(at.z - reach); z <= column(at.z + reach); ++z) {
            for (int x = column(at.x - reach); x <= column(at.x + reach); ++x) {
                if (made.has(x, z)) {
                    made.at(x, z) = 1;
                }
            }
        }
    };
    const auto along = [&](const Line& points, double reach) {
        for (std::size_t i = 0; i < points.size(); ++i) {
            mark(points[i], reach);
            const double length = i == 0 ? 0 : distance(points[i - 1], points[i]);
            for (double at = 0.5; at < length; at += 0.5) {
                mark({std::lerp(points[i - 1].x, points[i].x, at / length), std::lerp(points[i - 1].z, points[i].z, at / length)}, reach);
            }
        }
    };
    for (const Way& way : s.tile->ways) {
        along(way.points, std::max(1.0, way.width / 2.0));
    }
    for (const MapLine& line : lines.lines) {
        if (line.kind != LineKind::cliff) {
            along(line.points, 1);
        }
    }
    for (const Pole& pole : lines.poles) {
        mark(pole.at, 1);
    }
    for (const Spot& spot : s.tile->spots) {
        const bool natural = spot.kind == SpotKind::tree || spot.kind == SpotKind::peak || (spot.kind == SpotKind::place_name && spot.detail != "wilderness_hut");
        if (!natural) {
            mark(spot.at, 1);
        }
    }
    for (const Building& building : s.tile->buildings) {
        fill_outline(building.outline, s.x0, s.z0, 0, [&](int x, int z) { made.at(x, z) = 1; });
    }
    return made;
}

// A rock in the sea need not be reached on foot: the owner decided so on 29 December 2026 for the stacks of the ocean coast. That
// holds only if sea water of the map lies on every side of it, also beyond the border, and nothing made is on it. Whatever this
// cannot see to the end, such as land that goes on and on or a region without a tile, is no such rock.
class SeaRocks {
public:
    SeaRocks(const World& world, const Ground& g, const TileLines& lines) : home_{column(world.x0() / static_cast<double>(region_size)), column(world.z0() / static_cast<double>(region_size))} {
        regions_.emplace(home_, std::make_unique<Region>(&world, &g, made_things(*g.survey, lines)));
    }

    bool is_one(int x, int z) {
        constexpr std::size_t kLargest = 40000;  // columns; larger islands have paths
        std::set<std::pair<int, int>> seen{{x, z}};
        std::queue<std::pair<int, int>> next;
        next.emplace(x, z);
        while (!next.empty()) {
            const auto [px, pz] = next.front();
            next.pop();
            const Region* here = region_of(px, pz);
            if (here == nullptr) {
                return false;
            }
            const Ground& g = *here->ground;
            const Cover cover = g.cover.at(px, pz);
            if (cover == Cover::water) {
                const int area = g.survey->area.at(px, pz);
                if (area < 0 || g.survey->tile->areas[static_cast<std::size_t>(area)].kind != AreaKind::sea) {
                    return false;
                }
                // A fallen block that stands out of the sea belongs to the rock.
                if (here->world->state(here->world->get(px, kSea + Ground::floor_half(g.top.at(px, pz)), pz)).starts_with("minecraft:water[")) {
                    continue;
                }
            } else if (cover != Cover::green) {
                return false;
            }
            if (here->made.at(px, pz) != 0) {
                return false;
            }
            for (const int oz : {-1, 0, 1}) {
                for (const int ox : {-1, 0, 1}) {
                    if (seen.emplace(px + ox, pz + oz).second) {
                        next.emplace(px + ox, pz + oz);
                    }
                }
            }
            if (seen.size() > kLargest) {
                return false;
            }
        }
        return true;
    }

private:
    struct Region {
        Region(const World* w, const Ground* g, Field<std::uint8_t> m) : world(w), ground(g), made(std::move(m)) {}
        explicit Region(Tile t, const TileLines& lines)
            : tile(std::move(t)), built(build(tile, lines)), surveyed(survey(tile)), shaped(shape_ground(surveyed)), world(built.get()), ground(&shaped), made(made_things(surveyed, lines)) {}
        Tile tile;
        std::unique_ptr<World> built;
        Survey surveyed;
        Ground shaped;
        const World* world;
        const Ground* ground;
        Field<std::uint8_t> made;
    };
    const Region* region_of(int x, int z) {
        const std::pair at{column(x / static_cast<double>(region_size)), column(z / static_cast<double>(region_size))};
        const auto found = regions_.find(at);
        if (found != regions_.end()) {
            return found->second.get();
        }
        const std::filesystem::path tiles = std::filesystem::path(PROJECT_DIR) / "data/tiles";
        if (!has_tile(tiles, at.first, at.second)) {
            return nullptr;
        }
        return regions_.emplace(at, std::make_unique<Region>(load_tile(tiles, at.first, at.second), load_lines(tiles, at.first, at.second))).first->second.get();
    }
    std::pair<int, int> home_;
    std::map<std::pair<int, int>, std::unique_ptr<Region>> regions_;
};

struct CutOff {
    int pieces = 0, sea_rocks = 0;  // what fails, and what need not be reached
};
CutOff cut_off(const World& world, const Ground& g, const TileLines& lines) {
    const Walked here = walk(world, g);
    const int rx = here.pieces.empty() ? 0 : column(world.x0() / static_cast<double>(region_size)), rz = column(world.z0() / static_cast<double>(region_size));
    std::vector<bool> joined(here.pieces.size(), false);
    const std::filesystem::path tiles = tiles_folder;
    for (const Dir d : all_dirs) {
        const auto faces = [&](const std::array<int, 3>& at) {
            const int x = at[0] + dx(d), z = at[2] + dz(d);
            return x < world.x0() || z < world.z0() || x >= world.x0() + region_size || z >= world.z0() + region_size;
        };
        bool asked = false;
        for (std::size_t i = 1; i < here.pieces.size(); ++i) {
            asked = asked || (!joined[i] && std::ranges::any_of(here.pieces[i].edge, faces));
        }
        if (!asked || !has_tile(tiles, rx + dx(d), rz + dz(d))) {
            continue;
        }
        const Tile tile = load_tile(tiles, rx + dx(d), rz + dz(d));
        const auto beyond = build(tile);
        const Survey s = survey(tile);
        const Walked there = walk(*beyond, shape_ground(s));
        // The large piece here must reach the large piece there too, or the two would only be cut off together.
        const auto meets = [&](const Walked::Large& piece) {
            return !there.pieces.empty() && std::ranges::any_of(piece.edge, [&](const std::array<int, 3>& at) {
                return std::ranges::any_of(std::array{-1, 0, 1}, [&](int up) { return there.pieces[0].edge.contains({at[0] + dx(d), at[1] + up, at[2] + dz(d)}); });
            });
        };
        if (meets(here.pieces[0])) {
            for (std::size_t i = 1; i < here.pieces.size(); ++i) {
                joined[i] = joined[i] || meets(here.pieces[i]);
            }
        }
    }
    CutOff found;
    SeaRocks rocks(world, g, lines);
    for (std::size_t i = 1; i < here.pieces.size(); ++i) {
        const Walked::Large& p = here.pieces[i];
        const bool rock = !joined[i] && rocks.is_one(p.x, p.z);
        found.pieces += joined[i] || rock ? 0 : 1;
        found.sea_rocks += rock ? 1 : 0;
        std::println("  {} columns within {} {} to {} {} {}", p.columns, p.x0, p.z0, p.x1, p.z1, joined[i] ? "are reached through the next region" : rock ? "are a rock in the sea" : "cannot be reached");
    }
    if (found.sea_rocks > 0) {
        std::println("  {} rocks in the sea need not be reached", found.sea_rocks);
    }
    std::println("  {} of {} open columns can be reached on foot from each other", here.pieces.empty() ? 0 : here.pieces[0].columns, here.all);
    return found;
}
void walkable(const World& world, const Ground& g, const TileLines& lines = {}) { CHECK(cut_off(world, g, lines).pieces == 0); }

// Only a bare rock in the sea is let off. The same rock with something made on it or in a lake is not, nor is a walled piece of
// the mainland.
void only_sea_rocks_are_let_off() {
    enum class Case { bare, path, hut, fence, lake, walled };
    const auto look = [](Case what) {
        constexpr double kShoreAt = 200, kX = 350, kZ = 256, kRadius = 24;
        Tile tile;
        for (int z = -kMargin; z < kTileSide - kMargin; ++z) {
            for (int x = -kMargin; x < kTileSide - kMargin; ++x) {
                tile.land.push_back(6);
            }
        }
        Area water;
        water.id = 1;
        water.kind = what == Case::lake ? AreaKind::lake : AreaKind::sea;
        water.level = 0;
        water.outline.outer = {{kShoreAt, -200}, {800, -200}, {800, 800}, {kShoreAt, 800}};
        Line rock;
        for (int i = 0; i < 24; ++i) {
            rock.push_back(turned(kRadius, 0, i * 15.0, {kX, kZ}));
        }
        water.outline.holes = {rock};
        tile.areas = {water};
        if (what == Case::path) {
            Way path;
            path.id = 2;
            path.kind = WayKind::footway;
            path.points = {{kX - 12, kZ}, {kX + 12, kZ}};
            path.nodes = {1, 2};
            path.ground = {6, 6};
            path.width = 2;
            tile.ways = {path};
        }
        if (what == Case::hut) {
            Building hut;
            hut.id = 3;
            hut.height = 4;
            hut.sort = "hut";
            hut.outline.outer = {{kX - 3, kZ - 3}, {kX + 3, kZ - 3}, {kX + 3, kZ + 3}, {kX - 3, kZ + 3}};
            tile.buildings = {hut};
        }
        TileLines lines;
        const auto line = [&](LineKind kind, Line points) {
            MapLine made;
            made.id = 4;
            made.kind = kind;
            made.ground.assign(points.size(), 6);
            made.points = std::move(points);
            lines.lines.push_back(std::move(made));
        };
        if (what == Case::fence) {
            line(LineKind::fence, {{kX - 12, kZ}, {kX + 12, kZ}});
        }
        const auto world = build(tile, lines);
        const Survey s = survey(tile);
        const Ground g = shape_ground(s);
        if (what == Case::walled) {
            // Set by hand: the walls of the map all get gates.
            constexpr int kFrom = 60, kTo = 120, kDown = 140, kHigh = 3;
            const BlockId wall = world->id("stone_brick_wall");
            for (int i = 0; i <= kTo - kFrom; ++i) {
                for (const auto& [x, z] : {std::pair{kFrom + i, kDown + kFrom}, {kFrom + i, kDown + kTo}, {kFrom, kDown + kFrom + i}, {kTo, kDown + kFrom + i}}) {
                    for (int h = 0; h < kHigh; ++h) {
                        world->set(x, g.y_on(x, z) + h, z, wall);
                    }
                }
            }
        }
        return cut_off(*world, g, lines);
    };
    const CutOff bare = look(Case::bare);
    CHECK(bare.pieces == 0 && bare.sea_rocks == 1);
    for (const Case what : {Case::path, Case::hut, Case::fence, Case::lake}) {
        const CutOff found = look(what);
        CHECK(found.pieces == 1 && found.sea_rocks == 0);
    }
    const CutOff walled = look(Case::walled);
    CHECK(walled.pieces == 1 && walled.sea_rocks == 1);  // the bare rock lies off this shore too
}

// Where two named streets meet, a sign near by tells the name of each.
void corners_are_named(const Tile& tile, const World& world) {
    std::map<std::string, std::vector<Metres>> signs;
    const auto read = [&](const World& from) {
        for (const auto& [place, what] : from.written()) {
            if (const auto* sign = std::get_if<SignText>(&what)) {
                std::string text;
                for (const std::string& line : sign->front.lines) {
                    text += (line.empty() || text.empty() ? "" : " ") + line;
                }
                signs[text].push_back({place.x + 0.5, place.z + 0.5});
            }
        }
    };
    read(world);
    std::map<std::int64_t, std::pair<Metres, std::set<std::string>>> meetings;
    for (const Way& way : tile.ways) {
        const bool street = sort_of(way) == Sort::road || way.kind == WayKind::service || way.kind == WayKind::laneway || way.kind == WayKind::pedestrian;
        for (std::size_t i = 0; i < way.points.size() && street && !is_motorway(way) && !way.name.empty() && !way.bridge && !way.tunnel; ++i) {
            const Metres at = way.points[i];
            const double x = at.x - world.x0(), z = at.z - world.z0();
            if (std::min(x, z) >= 0 && std::max(x, z) < region_size) {
                auto& meeting = meetings[way.nodes[i]];
                meeting.first = at;
                meeting.second.insert(way.name);
            }
        }
    }
    constexpr double kNear = 32;
    const auto named = [&](const std::string& name, Metres at) {
        const auto found = signs.find(name);
        return found != signs.end() && std::ranges::any_of(found->second, [&](Metres m) { return distance(m, at) < kNear; });
    };
    // The signs of a corner at the edge may stand in the next region.
    std::set<std::pair<int, int>> beyond;
    for (const auto& [node, meeting] : meetings) {
        if (meeting.second.size() < 2 || std::ranges::all_of(meeting.second, [&](const std::string& name) { return named(name, meeting.first); })) {
            continue;
        }
        for (const double oz : {-kNear, 0.0, kNear}) {
            for (const double ox : {-kNear, 0.0, kNear}) {
                beyond.emplace(column((meeting.first.x + ox) / region_size), column((meeting.first.z + oz) / region_size));
            }
        }
    }
    beyond.erase({tile.region_x, tile.region_z});
    const std::filesystem::path tiles = tiles_folder;
    for (const auto& [x, z] : beyond) {
        if (has_tile(tiles, x, z)) {
            read(*build(load_tile(tiles, x, z)));
        }
    }
    int asked = 0, missing = 0;
    for (const auto& [node, meeting] : meetings) {
        for (const std::string& name : meeting.second) {
            if (meeting.second.size() < 2) {
                continue;
            }
            ++asked;
            if (!named(name, meeting.first) && ++missing <= 5) {
                std::println("  no sign for {} at {:.0f} {:.0f}", name, meeting.first.x, meeting.first.z);
            }
        }
    }
    std::println("  {} names at corners, {} missing", asked, missing);
    CHECK(missing <= asked / 20);
}

}  // namespace

// Without arguments: the map made by hand and three regions of the city. With "X,Z" ones: those regions of the true map.
// "--tiles=FOLDER" takes the tiles from there.
int main(int argc, char** argv) {
    std::vector<std::pair<int, int>> regions{{0, -1}, {0, 0}, {-1, -1}, {15, 5}};
    constexpr std::string_view kTiles = "--tiles=";
    if (argc > 1 && std::string_view(argv[1]).starts_with(kTiles)) {
        tiles_folder = std::string_view(argv[1]).substr(kTiles.size());
        ++argv;
        --argc;
    }
    if (argc > 1) {
        regions.clear();
    }
    for (int i = 1; i < argc; ++i) {
        const std::string_view text = argv[i];
        const std::size_t comma = text.find(',');
        int x = 0, z = 0;
        CHECK(comma != text.npos);
        CHECK(std::from_chars(text.data(), text.data() + comma, x).ec == std::errc{});
        CHECK(std::from_chars(text.data() + comma + 1, text.data() + text.size(), z).ec == std::errc{});
        regions.emplace_back(x, z);
    }
    for (const double degrees : argc > 1 ? std::vector<double>{} : std::vector{0.0, 20.0, 28.0, 62.0}) {
        std::println("by hand, {} degrees", degrees);
        const Tile west = small_map(0, degrees), east = small_map(1, degrees);
        borders_agree(west, east);
        lines_agree(*build(west, small_lines(0)), *build(east, small_lines(1)));
        for (const Tile* tile : {&west, &east}) {
            const auto world = build(*tile), again = build(*tile);
            CHECK(world->grid().sections().y == again->grid().sections().y);
            CHECK(world->palette().states().size() == again->palette().states().size());
            junctions_are_whole(*tile);
            drivable(*tile, *world, true);
            water_is_closed(*world);
            const Survey s = survey(*tile);
            walkable(*world, shape_ground(s));
        }
    }
    if (argc == 1) {
        dams_and_cliffs_stand();
        pits_are_dry();
        only_sea_rocks_are_let_off();
    }
    const std::filesystem::path tiles = tiles_folder;
    if (argc == 1) {
        high_dam_is_a_bank(tiles);
    }
    std::vector<Tile> real_ones;
    for (const auto& [x, z] : regions) {
        if (has_tile(tiles, x, z)) {
            real_ones.push_back(load_tile(tiles, x, z));
        }
    }
    for (const Tile& tile : real_ones) {
        std::println("region {},{}", tile.region_x, tile.region_z);
        junctions_are_whole(tile);
        const TileLines lines = load_lines(tiles, tile.region_x, tile.region_z);
        const auto world = build(tile, lines);
        drivable(tile, *world, false);
        water_is_closed(*world);
        wires_are_settled(*world);
        corners_are_named(tile, *world);
        const Survey s = survey(tile);
        const Ground g = shape_ground(s);
        tram_wires_hang_free(*world, s, g);
        trams_run_free(*world, s, g);
        walkable(*world, g, lines);
    }
    if (argc > 1) {
        CHECK(real_ones.size() == regions.size());
    } else if (real_ones.size() == regions.size()) {
        borders_agree(real_ones[0], real_ones[1]);
        borders_agree(real_ones[2], real_ones[0]);
        tram_wires_meet(real_ones[0], real_ones[1]);
        tram_wires_meet(real_ones[2], real_ones[0]);
    } else {
        std::println("no true tiles here: only the map made by hand was checked");
    }
    std::println("streets_test passed");
}

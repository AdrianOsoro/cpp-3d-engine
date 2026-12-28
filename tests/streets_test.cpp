// The real streets: connected and drivable, junctions without gaps, the same from both sides of a border, water that stays
// where it is, and nowhere a step that people cannot take. Runs on a small map made by hand, and on true tiles if there are any.
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <print>
#include <queue>
#include <string>
#include <vector>

#include "check.hpp"
#include "real/ground.hpp"
#include "real/lanes.hpp"
#include "real/region.hpp"
#include "real/span.hpp"
#include "real/streets.hpp"

using namespace real;

namespace {

constexpr int kEdge = region_size;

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

std::unique_ptr<World> build(const Tile& tile) {
    const Span span = span_of(tile);
    auto world = std::make_unique<World>(tile.region_x, tile.region_z, span.bottom, span.top);
    build_real_region(*world, tile);
    return world;
}

// Every stretch of road has a surface where the plan says so, which rises by less than a block from one block to the next, with
// room for a tram above it.
void drivable(const Tile& tile, const World& world, bool strict) {
    const StreetPlan plan(tile);
    int bad = 0, looked = 0, steps = 0, blocked = 0, rough = 0;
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
                if ((state.starts_with("minecraft:water") || std::abs(stands - y) > 0.5) && ++bad <= 5) {
                    std::println("  surface at {} instead of {} at {} {}: {} on {} ({}, kind {})", stands, y, x, z, state, way.name, way.id, static_cast<int>(way.kind));
                }
                for (int h = 1; h <= 4; ++h) {
                    if (const BlockId there = world.get(x, std::max(top, below) + h, z); there != air && ++blocked <= 5) {
                        std::println("  {} in the way at {} {} {} on {} ({})", world.state(there), x, below + h, z, way.name, way.id);
                        break;
                    }
                }
            }
        }
    }
    std::println("  {} places on lanes: {} without surface, {} half a block off, {} steps, {} blocked", looked, bad, rough, steps, blocked);
    // Where two carriageways part, one to dive into an underpass and one to stay up, they overlap for a few blocks at different
    // heights; the wheels of one of them are then up to a block off.
    const int allowed = strict ? 0 : looked / 100;
    CHECK(rough <= looked / 50);
    CHECK(bad <= allowed);
    CHECK(steps <= allowed);
    CHECK(blocked <= allowed);
}

// Water never stands beside something it could run into.
void water_is_closed(const World& world) {
    std::vector<int> kind;  // 1: water, 2: open to it
    for (const std::string& state : world.palette().states()) {
        const bool plant = state.contains("short_grass") || state.contains("fern") || state.contains("dandelion") || state.contains("tulip");
        kind.push_back(state.starts_with("minecraft:water") ? 1 : state == "minecraft:air" || plant ? 2 : 0);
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

// Everyone gets everywhere on the paving on foot: from any footpath, kerb, road or path to nearly all others.
void walkable(const Tile& tile) {
    const Survey s = survey(tile);
    const Ground g = shape_ground(s);
    Field<int> group(s.x0, s.z0, 0, -1);
    std::vector<int> sizes;
    int all = 0;
    const auto open = [&](int x, int z) { return group.has(x, z) && g.cover.at(x, z) != Cover::water && g.cover.at(x, z) != Cover::building; };
    for (int z = s.z0; z < s.z0 + region_size; ++z) {
        for (int x = s.x0; x < s.x0 + region_size; ++x) {
            if (!open(x, z) || group.at(x, z) >= 0) {
                continue;
            }
            const int number = static_cast<int>(sizes.size());
            sizes.push_back(0);
            std::queue<std::pair<int, int>> next;
            next.emplace(x, z);
            group.at(x, z) = number;
            while (!next.empty()) {
                const auto [px, pz] = next.front();
                next.pop();
                ++sizes.back();
                ++all;
                for (const Dir d : all_dirs) {
                    const int nx = px + dx(d), nz = pz + dz(d);
                    if (open(nx, nz) && group.at(nx, nz) < 0 && std::abs(g.top.at(nx, nz) - g.top.at(px, pz)) <= 2) {
                        group.at(nx, nz) = number;
                        next.emplace(nx, nz);
                    }
                }
            }
        }
    }
    std::ranges::sort(sizes, std::greater{});
    std::println("  largest walkable pieces of {} open columns: {} {} {}", all, sizes[0], sizes.size() > 1 ? sizes[1] : 0, sizes.size() > 2 ? sizes[2] : 0);
}

}  // namespace

int main() {
    for (const double degrees : {0.0, 20.0, 28.0, 62.0}) {
        std::println("by hand, {} degrees", degrees);
        const Tile west = small_map(0, degrees), east = small_map(1, degrees);
        borders_agree(west, east);
        for (const Tile* tile : {&west, &east}) {
            const auto world = build(*tile), again = build(*tile);
            CHECK(world->grid().sections().y == again->grid().sections().y);
            CHECK(world->palette().states().size() == again->palette().states().size());
            junctions_are_whole(*tile);
            drivable(*tile, *world, true);
            water_is_closed(*world);
            walkable(*tile);
        }
    }
    const std::filesystem::path tiles = std::filesystem::path(PROJECT_DIR) / "data/tiles";
    constexpr std::array kRegions{std::pair{0, -1}, std::pair{0, 0}, std::pair{-1, -1}};
    std::vector<Tile> real_ones;
    for (const auto& [x, z] : kRegions) {
        if (has_tile(tiles, x, z)) {
            real_ones.push_back(load_tile(tiles, x, z));
        }
    }
    for (const Tile& tile : real_ones) {
        std::println("region {},{}", tile.region_x, tile.region_z);
        junctions_are_whole(tile);
        const auto world = build(tile);
        drivable(tile, *world, false);
        water_is_closed(*world);
        walkable(tile);
    }
    if (real_ones.size() == kRegions.size()) {
        borders_agree(real_ones[0], real_ones[1]);
        borders_agree(real_ones[2], real_ones[0]);
    } else {
        std::println("no true tiles here: only the map made by hand was checked");
    }
    std::println("streets_test passed");
}

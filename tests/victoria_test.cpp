// The whole state from the map of Australia, looked at in nine small windows: a bay, a gold town, the Murray, the far east
// coast, cliffs, wooded ridges, a coal pit, the highest mountain and the southern tip. The windows are cut out of the map once,
// into data/osm/victoria_test_<windows>.osm.pbf. WHOLE=1 takes the whole map instead, SAVE=folder keeps the tiles, to compare the two.
// Passes at once without the data.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <print>
#include <set>
#include <string>

#include "check.hpp"
#include "real/cut_map.hpp"
#include "real/import.hpp"
#include "real/radar.hpp"
#include "real/victoria.hpp"

using namespace real;

namespace {

struct Window {
    const char* name;
    Degrees middle;
    const char* street;
    double low, high;  // the ground in the middle, metres above the sea
};
constexpr Window kWindows[]{{"Geelong", {-38.1485, 144.3605}, "Moorabool Street", 3, 35}, {"Ballarat", {-37.5622, 143.8560}, "Sturt Street", 415, 455},
                            {"Mildura", {-34.1870, 142.1600}, "Deakin Avenue", 35, 60}, {"Mallacoota", {-37.5590, 149.7550}, "Maurice Avenue", 1, 40},
                            {"Twelve Apostles", {-38.6640, 143.1040}, "Great Ocean Road", 15, 60},
                            {"Snowy River forest", {-37.10525, 148.45690}, "", 835, 875},
                            {"Yallourn open cut", {-38.1850, 146.3782}, "", -56, 30},
                            {"Mount Bogong", {-36.7322, 147.3061}, "", 1900, 1995}, {"Wilsons Promontory", {-39.0310, 146.3220}, "", 0.5, 60}};
constexpr int kReach = 4;  // regions on each side of the middle

std::array<int, 2> region_of(Metres p) { return {static_cast<int>(std::floor(p.x / region_size)), static_cast<int>(std::floor(p.z / region_size))}; }

// How long a metre is on the map there.
double stretch(Degrees at) {
    constexpr double kStep = 0.01;
    const Degrees north{at.lat + kStep, at.lon};
    // The meridian's true length for a hundredth of a degree, on the ellipsoid of WGS 84.
    constexpr double kA = 6378137, kF = 1 / 298.257223563, kE2 = kF * (2 - kF);
    const double s = std::sin((at.lat + kStep / 2) * std::numbers::pi / 180);
    const double radius = kA * (1 - kE2) / std::pow(1 - kE2 * s * s, 1.5);
    return distance(Projection::to_blocks(at), Projection::to_blocks(north)) / (radius * kStep * std::numbers::pi / 180);
}

}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    const auto start = std::chrono::steady_clock::now();
    const auto say = [&](const char* what) { std::println("{:6.1f} s  {}", std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), what); };
    for (const auto& [name, at] : {std::pair{"Melbourne", Degrees{-37.818, 144.967}}, {"Mildura", {-34.187, 142.16}}, {"Mallacoota", {-37.559, 149.755}}}) {
        std::println("a metre at {} is {:.5f} blocks", name, stretch(at));
        CHECK(std::abs(stretch(at) - 1) < 0.0025);
    }
    const std::filesystem::path data = std::filesystem::path(PROJECT_DIR) / "data";
    ImportOptions options;
    options.osm = data / "osm/australia.osm.pbf";
    if (!std::filesystem::exists(options.osm)) {
        std::println("the map of Australia is not here: not checked");
        return 0;
    }
    // The windows are cut out of the map once: the whole of it takes 5 GB. Far enough round them that the smoothing of the land
    // and every outline that reaches in are the same as from the whole map.
    const bool whole = std::getenv("WHOLE") != nullptr;
    const auto small = data / ("osm/victoria_test_" + std::to_string(std::size(kWindows)) + ".osm.pbf");
    if (!whole && (!std::filesystem::exists(small) || std::filesystem::last_write_time(small) < std::filesystem::last_write_time(options.osm))) {
        std::println("cutting the windows out of the map of Australia, once");
        std::vector<Degrees> middles;
        for (const Window& w : kWindows) {
            middles.push_back(w.middle);
        }
        cut_map(options.osm, small, middles, 20'000, around_victoria(), "Victoria");
        say("cut out");
    }
    options.osm = whole ? options.osm : small;
    options.round = around_victoria(), options.state = "Victoria", options.window = {{{-39.95, 140.55}, {-33.7, 150.35}}};
    MapData map = read_map(options);
    say("read");
    tidy(map);
    say("tidied");
    std::println("{} ways, {} buildings, {} areas, {} spots, {} lines of coast, {} rings of border, {} problems", map.ways.size(), map.buildings.size(), map.areas.size(), map.spots.size(), map.coasts.size(), map.state.size(), map.problems.size());
    const auto state = regions_in(map, options);
    std::println("{} regions in the state", state.size());
    const std::set<std::array<int, 2>> in_state(state.begin(), state.end());
    CHECK(in_state.contains(region_of(Projection::to_blocks({-36.1240, 146.8880}))));   // Wodonga
    CHECK(!in_state.contains(region_of(Projection::to_blocks({-36.0500, 146.9200}))));  // Albury, over the Murray
    CHECK(!in_state.contains(region_of(Projection::to_blocks({-37.5000, 140.8000}))));  // South Australia

    std::vector<std::array<int, 2>> regions;
    for (const Window& w : kWindows) {
        const auto [x, z] = region_of(Projection::to_blocks(w.middle));
        for (int dz = -kReach; dz <= kReach; ++dz) {
            for (int dx = -kReach; dx <= kReach; ++dx) {
                if (in_state.contains({x + dx, z + dz})) {
                    regions.push_back({x + dx, z + dz});
                }
            }
        }
    }
    const TileMaker maker(std::move(map), data / "height", regions);
    say("land prepared");
    // One window after the other, for the tiles of all together take a gigabyte.
    struct Place {
        const char* what;
        Degrees at;
        float low, high;
    };
    const Place places[]{{"a cliff at the Twelve Apostles, 6 m from its edge; it was 12.7 m when the sea drew the land down", {-38.666314, 143.106156}, 20, 40},
                         {"the broad stack in the east", {-38.66832, 143.10779}, 45, 45}, {"the narrower one beside it", {-38.66830, 143.10686}, 32, 32},
                         {"open sea beyond both", {-38.66950, 143.10730}, -99, -1}, {"Corio Bay", {-38.1400, 144.3750}, -99, -1},
                         {"the sea off Mallacoota", {-37.5690, 149.7750}, -99, -1}, {"Norman Bay", {-39.0310, 146.3050}, -99, -1},
                         {"the floor of the open cut, dry below the sea", {-38.18568, 146.37816}, -56, -30}};
    std::set<const Place*> seen;
    Radar radar(data / "height");
    long murray = 0, same = 0, checked = 0, made = 0, compared = 0;
    bool lake_seen = false;
    for (const Window& w : kWindows) {
        const auto [x, z] = region_of(Projection::to_blocks(w.middle));
        std::map<std::array<int, 2>, Tile> tiles;
        for (const auto& r : regions) {
            if (std::abs(r[0] - x) <= kReach && std::abs(r[1] - z) <= kReach) {
                tiles.emplace(r, maker.make(r[0], r[1]));
                if (const char* folder = std::getenv("SAVE")) {
                    save_tile(folder, tiles.at(r)), save_lines(folder, maker.lines(r[0], r[1]));
                }
            }
        }
        made += static_cast<long>(tiles.size());
        const auto ground = [&](Degrees at) {
            const Metres p = Projection::to_blocks(at);
            return tiles.at(region_of(p)).height(static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.z)));
        };
        std::set<std::string> streets;
        float low = 1e9, high = -1e9, worst = 0;
        Metres worst_at{};
        long sea = 0, buildings = 0, far_off = 0;
        for (const auto& [place, tile] : tiles) {
            for (const Way& way : tile.ways) {
                streets.insert(way.name);
            }
            for (const float h : tile.land) {
                low = std::min(low, h), high = std::max(high, h), sea += h < 0;
            }
            buildings += static_cast<long>(tile.buildings.size());
            for (const Area& a : tile.areas) {
                murray += a.kind == AreaKind::river && a.outline.outer.size() > 100 && place[1] < -600;
            }
            for (int dz = 16; dz < region_size; dz += 32) {
                for (int dx = 16; dx < region_size; dx += 32) {
                    const Metres p{place[0] * 512.0 + dx + 0.5, place[1] * 512.0 + dz + 0.5};
                    const float off = off_radar(radar, tile, p), land = tile.height(static_cast<int>(p.x - 0.5), static_cast<int>(p.z - 0.5));
                    ++compared;
                    if (land < 0) {  // below the sea is only water, or the floor of a pit
                        CHECK(std::ranges::any_of(tile.areas, [&](const Area& a) { return (is_wet(a) || a.kind == AreaKind::quarry) && (inside(a.outline, p) || distance_to_line(p, a.outline.outer) < 60); }));
                    }
                    if (std::abs(off) > kRadarOff && land > Land::kPitFloor && !near_water(tile, p)) {
                        ++far_off;
                        if (std::abs(off) > std::abs(worst)) {
                            worst = off, worst_at = p;
                        }
                    }
                }
            }
        }
        const Degrees there = Projection::to_degrees(worst_at);
        std::println("{}: ground {:.1f}, land {:.1f} to {:.1f}, {:.0f} % below the sea, {} buildings, {} places over 15 m off the radar", w.name, ground(w.middle), low, high, 100.0 * static_cast<double>(sea) / (81.0 * kTileSide * kTileSide), buildings, far_off);
        if (far_off > 0) {
            std::println("  the worst by {:.1f} m at {:.5f} {:.5f}", worst, there.lat, there.lon);
        }
        CHECK(ground(w.middle) >= w.low && ground(w.middle) <= w.high);
        CHECK(streets.contains(w.street));
        CHECK(low > -60 && high < 2000);
        CHECK(far_off == 0);
        for (const Place& place : places) {
            if (tiles.contains(region_of(Projection::to_blocks(place.at)))) {
                std::println("  {}: {:.1f} m", place.what, ground(place.at));
                CHECK(ground(place.at) >= place.low && ground(place.at) <= place.high);
                seen.insert(&place);
            }
        }
        const Degrees wendouree{-37.5500, 143.8330};
        if (const auto tile = tiles.find(region_of(Projection::to_blocks(wendouree))); tile != tiles.end()) {
            const auto lake = std::ranges::find_if(tile->second.areas, [&](const Area& a) { return a.kind == AreaKind::lake && inside(a.outline, Projection::to_blocks(wendouree)); });
            CHECK(lake != tile->second.areas.end() && lake->name == "Lake Wendouree" && lake->level > 425 && lake->level < 450);
            lake_seen = true;
        }

        for (const auto& [place, a] : tiles) {
            for (const auto& [dx, dz] : {std::array{1, 0}, std::array{0, 1}}) {
                const auto next = tiles.find({place[0] + dx, place[1] + dz});
                for (int along = -kMargin; next != tiles.end() && along < region_size + kMargin; ++along) {
                    for (int over = -kMargin; over < kMargin; ++over) {
                        const int column = dx ? (place[0] + 1) * region_size + over : place[0] * region_size + along, row = dz ? (place[1] + 1) * region_size + over : place[1] * region_size + along;
                        CHECK(a.height(column, row) == next->second.height(column, row));
                    }
                }
            }
        }
        // A wire hangs from the same height on both sides of a border, and where a tile knows the land it is that land.
        for (const auto& [place, tile] : tiles) {
            const TileLines here = maker.lines(place[0], place[1]), next = maker.lines(place[0] + 1, place[1]);
            for (const MapLine& line : here.lines) {
                CHECK(line.ground.size() == line.points.size());
                for (std::size_t i = 0; i < line.points.size(); ++i) {
                    const Metres p = line.points[i];
                    const auto in_water = [&](const Area& a) {  // there the tile holds the bed
                        return (a.kind == AreaKind::sea || a.kind == AreaKind::lake || a.kind == AreaKind::river || a.kind == AreaKind::swimming_pool) && (inside(a.outline, p) || distance_to_line(p, a.outline.outer) < 2 ||
                               std::ranges::any_of(a.outline.holes, [&](const Line& island) { return distance_to_line(p, island) < 2; }));
                    };
                    if (tile_box(place[0], place[1]).holds(p) && std::ranges::none_of(tile.areas, in_water)) {
                        const float land = tile.height(static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.z)));
                        if (std::abs(land - line.ground[i]) >= 3) {
                            const Degrees at = Projection::to_degrees(p);
                            std::println("line {} of kind {} at {:.5f} {:.5f}: tile {:.1f}, line {:.1f}", line.id, static_cast<int>(line.kind), at.lat, at.lon, land, line.ground[i]);
                        }
                        CHECK(std::abs(land - line.ground[i]) < 3);
                        ++checked;
                    }
                }
                for (const MapLine& other : next.lines) {
                    if (other.id == line.id) {
                        CHECK(other.ground == line.ground);
                        ++same;
                    }
                }
            }
        }
    }
    CHECK(seen.size() == std::size(places) && lake_seen);
    CHECK(murray > 0);  // the Murray, which is an outline of many pieces
    std::println("{} places compared with the radar", compared);
    std::println("{} points of lines on their land, {} lines alike across a border", checked, same);
    CHECK(same > 0 && checked > 0);
    std::println("victoria_test: all passed, {} tiles", made);
}

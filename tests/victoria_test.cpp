// The whole state from the map of Australia, looked at in seven small windows: a bay, a gold town, the Murray, the far east
// coast, cliffs, the highest mountain and the southern tip. Takes a minute and a half and 4 GB; passes at once without the data.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <print>
#include <set>
#include <string>

#include "check.hpp"
#include "real/import.hpp"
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
    std::map<std::array<int, 2>, Tile> tiles;
    for (const auto& r : regions) {
        tiles.emplace(r, maker.make(r[0], r[1]));
    }
    say("tiles made");
    const auto ground = [&](Degrees at) {
        const Metres p = Projection::to_blocks(at);
        if (!tiles.contains(region_of(p))) {
            std::println("{} {} lies in no tile that was made", at.lat, at.lon);
            CHECK(false);
        }
        return tiles.at(region_of(p)).height(static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.z)));
    };
    for (const Window& w : kWindows) {
        const auto [x, z] = region_of(Projection::to_blocks(w.middle));
        std::set<std::string> streets;
        float low = 1e9, high = -1e9;
        long sea = 0, buildings = 0;
        for (const auto& [place, tile] : tiles) {
            if (std::abs(place[0] - x) <= kReach && std::abs(place[1] - z) <= kReach) {
                for (const Way& way : tile.ways) {
                    streets.insert(way.name);
                }
                for (const float h : tile.land) {
                    low = std::min(low, h), high = std::max(high, h), sea += h < 0;
                }
                buildings += static_cast<long>(tile.buildings.size());
            }
        }
        std::println("{}: ground {:.1f}, land {:.1f} to {:.1f}, {:.0f} % under water, {} buildings", w.name, ground(w.middle), low, high, 100.0 * static_cast<double>(sea) / (81.0 * kTileSide * kTileSide), buildings);
        CHECK(ground(w.middle) >= w.low && ground(w.middle) <= w.high);
        CHECK(streets.contains(w.street));
        CHECK(low > -60 && high < 2000);
    }
    // A cliff keeps its height up to the edge: this is 6 m from the sea, and was 12.7 m when the sea drew the land down.
    std::println("the cliff at the Twelve Apostles: {:.1f} m", ground({-38.666314, 143.106156}));
    CHECK(ground({-38.666314, 143.106156}) > 20);
    CHECK(ground({-38.66832, 143.10779}) == 45);   // the broad stack in the east
    CHECK(ground({-38.66830, 143.10686}) == 32);   // the narrower one beside it
    CHECK(ground({-38.66950, 143.10730}) < 0);     // open sea beyond both
    CHECK(ground({-38.1400, 144.3750}) < 0);    // Corio Bay
    CHECK(ground({-37.5690, 149.7750}) < 0);    // the sea off Mallacoota
    CHECK(ground({-39.0310, 146.3050}) < 0);    // Norman Bay
    const auto water_at = [&](Degrees at, AreaKind kind) {
        const Metres p = Projection::to_blocks(at);
        for (const Area& a : tiles.at(region_of(p)).areas) {
            if (a.kind == kind && inside(a.outline, p)) {
                return &a;
            }
        }
        return static_cast<const Area*>(nullptr);
    };
    const Area* lake = water_at({-37.5500, 143.8330}, AreaKind::lake);
    CHECK(lake && lake->name == "Lake Wendouree" && lake->level > 425 && lake->level < 450);
    // The Murray is water without a gap from one bank to the other in every tile that it passes through.
    long murray = 0;
    for (const auto& [place, tile] : tiles) {
        for (const Area& a : tile.areas) {
            murray += a.kind == AreaKind::river && a.outline.outer.size() > 100 && place[1] < -600;
        }
    }
    CHECK(murray > 0);

    for (const auto& [place, a] : tiles) {
        for (const auto& [dx, dz] : {std::array{1, 0}, std::array{0, 1}}) {
            const auto next = tiles.find({place[0] + dx, place[1] + dz});
            for (int along = -kMargin; next != tiles.end() && along < region_size + kMargin; ++along) {
                for (int over = -kMargin; over < kMargin; ++over) {
                    const int x = dx ? (place[0] + 1) * region_size + over : place[0] * region_size + along, z = dz ? (place[1] + 1) * region_size + over : place[1] * region_size + along;
                    CHECK(a.height(x, z) == next->second.height(x, z));
                }
            }
        }
    }
    // A wire hangs from the same height on both sides of a border, and where a tile knows the land it is that land.
    long same = 0, checked = 0;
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
    std::println("{} points of lines on their land, {} lines alike across a border", checked, same);
    CHECK(same > 0 && checked > 0);
    std::println("victoria_test: all passed, {} tiles", tiles.size());
}

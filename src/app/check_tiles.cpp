// Judges all tiles of an import: check_tiles TILES REPORT.csv [x0 z0 x1 z1]
//   - every tile can be read, and none is missing in the middle of others
//   - neighbours hold the same land where they overlap, and the same ways and buildings across their border
//   - no pit is deeper than can be built (Land::kPitFloor), nor has a lake in one its level below that
//   - the land follows the radar: every place more than 15 m away from it is counted, unless the sea, a lake or a river lies
//     within 200 m, where the land is drawn otherwise on purpose
// The report has a line for each tile with such places, the worst first. Environment: THREADS; LIST=file looks only
// at the tiles named in it, one in a line as 12_-7, and at those round them.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <optional>
#include <print>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "real/houses.hpp"
#include "real/lines.hpp"
#include "real/radar.hpp"
#include "real/shapes.hpp"

using namespace real;

namespace {

constexpr int kStep = 32;          // blocks between the places looked at

struct Fault {
    int x = 0, z = 0, places = 0;
    float land = 0, radar = 0;  // at the worst place
    Degrees at{};
    std::string cause;
    float off() const { return std::abs(land - radar); }
};

std::string cause_of(const Tile& tile, Metres p, float land, float radar) {
    double roofs = 0;
    for (const Building& b : tile.buildings) {
        if (distance(centre_of(b.outline.outer), p) < 60) {
            roofs += area_of(b.outline) * static_cast<double>(b.height - b.from);
        }
    }
    if (land < radar && roofs / 11300 > 3) {
        return "buildings";
    }
    for (const Area& a : tile.areas) {
        if (a.kind == AreaKind::quarry && box_of(a.outline.outer).wider(100).holds(p)) {
            return "quarry";
        }
    }
    return std::ranges::any_of(tile.areas, [](const Area& a) { return a.kind == AreaKind::sea; }) ? "coast" : "unknown";
}

// How far a pit in the tile goes below what can be built; empty if none does. Only a quarry can be dry below the sea.
std::string too_deep(const Tile& tile) {
    std::vector<const Area*> pits, water;
    for (const Area& a : tile.areas) {
        if (a.kind == AreaKind::quarry) {
            pits.push_back(&a);
        } else if (a.kind == AreaKind::sea || a.kind == AreaKind::lake || a.kind == AreaKind::river || a.kind == AreaKind::swimming_pool) {
            water.push_back(&a);
        }
    }
    if (pits.empty()) {
        return {};
    }
    for (const Area* lake : water) {
        if (lake->kind != AreaKind::sea && lake->level < Land::kPitFloor) {
            return std::format("area {} has its water at {}", lake->id, lake->level);
        }
    }
    float lowest = Land::kPitFloor;
    long columns = 0;
    const Box box = tile_box(tile.region_x, tile.region_z);
    for (int z = static_cast<int>(box.z0); z < static_cast<int>(box.z1); ++z) {
        for (int x = static_cast<int>(box.x0); x < static_cast<int>(box.x1); ++x) {
            const float land = tile.height(x, z);
            if (land < Land::kPitFloor && std::ranges::none_of(water, [&](const Area* a) { return inside(a->outline, {x + 0.5, z + 0.5}); })) {
                lowest = std::min(lowest, land), ++columns;
            }
        }
    }
    return columns ? std::format("{} columns down to {}", columns, lowest) : std::string{};
}

// What differs between a tile and its neighbour in the east or south; empty if nothing does.
std::string differ(const Tile& a, const Tile& b) {
    const Box one = tile_box(a.region_x, a.region_z), other = tile_box(b.region_x, b.region_z);
    const int x0 = static_cast<int>(std::max(one.x0, other.x0)), x1 = static_cast<int>(std::min(one.x1, other.x1));
    const int z0 = static_cast<int>(std::max(one.z0, other.z0)), z1 = static_cast<int>(std::min(one.z1, other.z1));
    for (int z = z0; z < z1; ++z) {
        for (int x = x0; x < x1; ++x) {
            if (a.height(x, z) != b.height(x, z)) {
                return std::format("land at {},{}: {} and {}", x, z, a.height(x, z), b.height(x, z));
            }
        }
    }
    const Box both{static_cast<double>(x0) + 1, static_cast<double>(z0) + 1, static_cast<double>(x1) - 1, static_cast<double>(z1) - 1};
    const auto lacks = [&](const auto& mine, const auto& its, auto&& meets, auto&& same) {
        std::unordered_map<std::int64_t, std::size_t> known;
        for (std::size_t i = 0; i < its.size(); ++i) {
            known[its[i].id] = i;
        }
        for (const auto& thing : mine) {
            if (meets(thing)) {
                const auto found = known.find(thing.id);
                if (found == known.end() || !same(thing, its[found->second])) {
                    return thing.id;
                }
            }
        }
        return std::int64_t{0};
    };
    const auto way_meets = [&](const Way& w) { return line_meets(w.points, both); };
    const auto way_same = [](const Way& v, const Way& w) { return v.name == w.name && v.width == w.width && v.points.size() == w.points.size() && v.ground == w.ground; };
    const auto building_meets = [&](const Building& v) { return outline_meets(v.outline, both); };
    const auto building_same = [](const Building& v, const Building& w) { return v.height == w.height && v.from == w.from && v.name == w.name && v.sort == w.sort && std::ranges::equal(v.outline.outer, w.outline.outer, [](Metres p, Metres q) { return p.x == q.x && p.z == q.z; }); };
    for (const auto& [mine, its] : {std::pair{&a, &b}, {&b, &a}}) {
        if (const auto id = lacks(mine->ways, its->ways, way_meets, way_same)) {
            return std::format("way {}", id);
        }
        if (const auto id = lacks(mine->buildings, its->buildings, building_meets, building_same)) {
            return std::format("building {}", id);
        }
    }
    return {};
}

}  // namespace

int main(int argc, char** argv) try {
    if (argc != 3 && argc != 7) {
        std::println(stderr, "check_tiles TILES REPORT.csv [x0 z0 x1 z1]");
        return 2;
    }
    const std::filesystem::path tiles = argv[1];
    std::map<int, std::vector<int>> rows;  // z, then the x of its tiles
    std::set<std::pair<int, int>> asked_for;
    const char* list = std::getenv("LIST");
    if (list) {
        std::ifstream file(list);
        for (std::string line; std::getline(file, line);) {
            int x = 0, z = 0;
            if (std::sscanf(line.c_str(), "%d_%d", &x, &z) != 2) {
                throw std::runtime_error("LIST needs one region in each line, as 12_-7");
            }
            for (int side = 0; side < 9; ++side) {
                asked_for.insert({x + side % 3 - 1, z + side / 3 - 1});
            }
        }
        if (asked_for.empty()) {
            throw std::runtime_error(std::string("no regions in ") + list);
        }
    }
    long count = 0;
    for (const auto& entry : std::filesystem::directory_iterator(tiles)) {
        int x = 0, z = 0;
        if (entry.path().extension() == ".bin" && std::sscanf(entry.path().filename().c_str(), "%d_%d.bin", &x, &z) == 2 &&
            (!list || asked_for.contains({x, z})) && (argc == 3 || (x >= std::atoi(argv[3]) && z >= std::atoi(argv[4]) && x <= std::atoi(argv[5]) && z <= std::atoi(argv[6])))) {
            rows[z].push_back(x), ++count;
        }
    }
    std::vector<int> all_z;
    long holes = 0;
    for (auto& [z, row] : rows) {
        std::ranges::sort(row);
        all_z.push_back(z);
    }
    const auto there = [&](int x, int z) {
        const auto row = rows.find(z);
        return row != rows.end() && std::ranges::binary_search(row->second, x);
    };
    for (const auto& [z, row] : rows) {
        for (int x = row.front(); x <= row.back(); ++x) {
            if (!there(x, z) && !has_tile(tiles, x, z) && there(x, z - 1) && there(x, z + 1) && there(x - 1, z) && there(x + 1, z)) {
                std::println("missing: {}_{}", x, z);
                ++holes;
            }
        }
    }
    const char* threads = std::getenv("THREADS");
    Radar radar(std::filesystem::path(PROJECT_DIR) / "data/height");
    std::mutex lock;
    std::vector<Fault> faults;
    long unread = 0, seams = 0, deep = 0, borders = 0, read = 0;
    std::atomic<std::size_t> next = 0;
    const auto work = [&] {
        for (std::size_t n = next++; n < all_z.size(); n = next++) {
            const int z = all_z[n];
            std::vector<Fault> found;
            std::vector<std::string> wrong;
            long bad = 0, looked = 0, unreadable = 0;
            std::vector<std::string> pits;
            const auto load = [&](int x, int row) -> std::optional<Tile> {
                if (!there(x, row)) {
                    return std::nullopt;
                }
                try {
                    if (row == z) {
                        load_lines(tiles, x, row);
                    }
                    std::optional<Tile> tile = load_tile(tiles, x, row);
                    std::ranges::move(load_houses(tiles, x, row).houses, std::back_inserter(tile->buildings));
                    return tile;
                } catch (const std::exception& problem) {
                    if (row == z) {
                        ++unreadable, wrong.push_back(problem.what());
                    }
                    return std::nullopt;
                }
            };
            std::optional<Tile> west;
            for (const int x : rows.at(z)) {
                std::optional<Tile> tile = load(x, z);
                if (!tile) {
                    west.reset();
                    continue;
                }
                if (const auto what = too_deep(*tile); !what.empty()) {
                    pits.push_back(std::format("too deep: {}_{} {}", x, z, what));
                }
                if (west && west->region_x == x - 1) {
                    ++looked;
                    if (const auto what = differ(*west, *tile); !what.empty()) {
                        ++bad, wrong.push_back(std::format("{}_{} and {}_{} differ: {}", x - 1, z, x, z, what));
                    }
                }
                if (const auto south = load(x, z + 1)) {
                    ++looked;
                    if (const auto what = differ(*tile, *south); !what.empty()) {
                        ++bad, wrong.push_back(std::format("{}_{} and {}_{} differ: {}", x, z, x, z + 1, what));
                    }
                }
                Fault fault{x, z, 0, 0, 0, {}, {}};
                Metres worst{};
                std::vector<Tile> round;  // the eight neighbours, asked only when something is wrong here
                bool asked = false;
                for (int dz = kStep / 2; dz < region_size; dz += kStep) {
                    for (int dx = kStep / 2; dx < region_size; dx += kStep) {
                        const Metres p{x * 512.0 + dx + 0.5, z * 512.0 + dz + 0.5};
                        const float land = tile->height(x * region_size + dx, z * region_size + dz);
                        const Degrees at = Projection::to_degrees(p);
                        auto heights = radar.round(at);
                        if (heights) {  // the deepest pits end at the world's floor
                            heights->first = std::max(heights->first, Land::kPitFloor), heights->second = std::max(heights->second, Land::kPitFloor);
                        }
                        if (!heights || (land >= heights->first - kRadarOff && land <= heights->second + kRadarOff) || near_water(*tile, p)) {
                            continue;
                        }
                        if (!asked) {
                            asked = true;
                            for (int side = 0; side < 9; ++side) {
                                if (side != 4) {
                                    if (auto other = load(x + side % 3 - 1, z + side / 3 - 1)) {
                                        round.push_back(std::move(*other));
                                    }
                                }
                            }
                        }
                        if (std::ranges::any_of(round, [&](const Tile& t) { return near_water(t, p); })) {
                            continue;
                        }
                        ++fault.places;
                        const float nearest = land < heights->first ? heights->first : heights->second;
                        if (std::abs(land - nearest) > fault.off()) {
                            fault.land = land, fault.radar = nearest, fault.at = at, worst = p;
                        }
                    }
                }
                if (fault.places > 0) {
                    fault.cause = cause_of(*tile, worst, fault.land, fault.radar);
                    found.push_back(std::move(fault));
                }
                west = std::move(tile);
            }
            const std::lock_guard guard(lock);
            faults.insert(faults.end(), found.begin(), found.end());
            for (const auto& line : wrong) {
                if (unread + seams < 200) {
                    std::println("{}", line);
                }
            }
            for (const auto& line : pits) {  // all of them: they have to be made again
                std::println("{}", line);
            }
            deep += static_cast<long>(pits.size()), unread += unreadable, seams += bad, borders += looked;
            const long before = read;
            read += static_cast<long>(rows.at(z).size());
            if (before / 50000 != read / 50000) {
                std::println("{} of {} tiles", read, count);
                std::fflush(stdout);
            }
        }
    };
    {
        std::vector<std::jthread> crew;
        for (int i = 0; i < (threads ? std::max(1, std::atoi(threads)) : 4); ++i) {
            crew.emplace_back(work);
        }
    }
    std::ranges::sort(faults, [](const Fault& a, const Fault& b) { return a.off() > b.off(); });
    std::ofstream report(argv[2]);
    std::println(report, "tile,places,land,radar,latitude,longitude,cause");
    long places = 0;
    std::map<std::string, long> causes;
    for (const Fault& f : faults) {
        std::println(report, "{}_{},{},{:.1f},{:.0f},{:.5f},{:.5f},{}", f.x, f.z, f.places, f.land, f.radar, f.at.lat, f.at.lon, f.cause);
        places += f.places, ++causes[f.cause];
    }
    std::println("{} tiles, {} unreadable, {} missing among others, {} borders of which {} differ", count, unread, holes, borders, seams);
    std::println("{} tiles with a pit deeper than {} m", deep, Land::kPitFloor);
    std::println("{} tiles have {} places more than {} m from the radar and more than {} m from water", faults.size(), places, kRadarOff, kRadarFromWater);
    for (const auto& [cause, n] : causes) {
        std::println("  {:7} tiles: {}", n, cause);
    }
    return unread + holes + seams + deep > 0;
} catch (const std::exception& problem) {
    std::println(stderr, "check_tiles: {}", problem.what());
    return 1;
}

// The country: runways carry the right numbers, and whole regions away from the city meet at their borders, hold no block that
// changes by itself and are built in time. Without arguments: the airport, Geelong's waterfront and some towns.
// With "X,Z" ones: those regions, each with its neighbours to the east and south. TILES names another folder of tiles.
#include <unistd.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <print>
#include <stdexcept>
#include <string>
#include <vector>

#include "check.hpp"
#include "real/airfields.hpp"
#include "real/fences.hpp"
#include "real/ground.hpp"
#include "real/survey.hpp"
#include "real/region.hpp"
#include "real/span.hpp"

namespace {

int problems = 0;

void numbers() {
    using real::runway_number;
    // Blocks run 8 degrees off the compass; these are the true ends of the runways, checked against the published charts' names.
    const real::Metres west{-15091.9, -15470.7}, east{-12813, -15628.1}, north{-14103.6, -16460.4}, south{-13064.8, -12959.3};
    CHECK(runway_number("09/27", west, east) == "09");
    CHECK(runway_number("09/27", east, west) == "27");
    CHECK(runway_number("16/34", north, south) == "16");
    CHECK(runway_number("16/34", south, north) == "34");
    CHECK(runway_number("16L/34R", south, north) == "34R");
    CHECK(runway_number("18/36", {-40014.8, 29228.5}, {-39974.9, 32270.7}) == "18");
    CHECK(runway_number("", west, east).empty());
    CHECK(runway_number("grass", west, east).empty());
}

// The list comes back from its file as it was, a damaged file is refused, and a missing one means no airfields.
void files() {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / ("towns_test." + std::to_string(getpid()));
    CHECK(real::load_airfields(folder) == nullptr);
    const std::vector<real::AirStrip> strips{{real::StripKind::runway, "16/34", 45, false, {{-100.5, 20}, {300, 1000.1}}}, {real::StripKind::taxiway, "", 0, true, {{1, 2}, {3, 4}, {5, 6}}}, {real::StripKind::stand, "D12", 0, false, {{7, 8}}}, {real::StripKind::helipad, "", 9, false, {{-7.5, 8}}}};
    CHECK(real::save_airfields(folder, strips));
    CHECK(!real::save_airfields(folder, strips));  // unchanged: the file stays
    const auto back = real::load_airfields(folder);
    CHECK(back != nullptr && back->strips.size() == strips.size() && back == real::load_airfields(folder));
    for (std::size_t i = 0; i < strips.size(); ++i) {
        const real::AirStrip &a = strips[i], &b = back->strips[i];
        CHECK(a.kind == b.kind && a.ref == b.ref && a.width == b.width && a.grass == b.grass && a.points.size() == b.points.size());
        for (std::size_t k = 0; k < a.points.size(); ++k) {
            CHECK(real::distance(a.points[k], b.points[k]) < 0.05);
        }
    }
    CHECK(real::load_lines(folder, 3, 4).airfields == back);  // also where a region has no lines
    // The grounds are a list of their own, and neither file is taken for the other.
    CHECK(real::load_lines(folder, 3, 4).grounds == nullptr);
    CHECK(real::save_airfields(folder, {{real::StripKind::turf, "", 0, false, {{0, 0}, {90, 0}, {90, 90}}}, {real::StripKind::enclosure, "red panda", 0, false, {{0, 0}, {9, 0}, {9, 9}}}}, real::kGrounds));
    const auto grounds = real::load_lines(folder, 3, 4).grounds;
    CHECK(grounds != nullptr && grounds->strips.size() == 2 && grounds->strips[1].kind == real::StripKind::enclosure && grounds->strips[1].ref == "red panda");
    fs::copy_file(real::airfields_file(folder), real::airfields_file(folder, real::kGrounds), fs::copy_options::overwrite_existing);
    CHECK(real::airfields_beside(folder, real::kGrounds) == nullptr);
    const fs::path path = real::airfields_file(folder);
    std::ifstream in(path, std::ios::binary);
    const std::string whole{std::istreambuf_iterator<char>(in), {}};
    for (std::size_t at = 0; at <= whole.size(); ++at) {
        for (const bool cut : {true, false}) {
            if (at == whole.size()) {
                continue;
            }
            std::string bad = cut ? whole.substr(0, at) : whole;
            if (!cut) {
                bad[at] = static_cast<char>(bad[at] ^ 1);
            }
            fs::remove(path);
            CHECK(real::load_airfields(folder) == nullptr);  // forgets the last one
            std::ofstream(path, std::ios::binary) << bad;
            bool refused = false;
            try {
                (void)real::load_airfields(folder);
            } catch (const std::runtime_error& problem) {
                refused = std::string_view(problem.what()).contains(path.string());
            }
            CHECK(refused);
        }
    }
    fs::remove_all(folder);
}

// No tree and no fence stands on a runway or taxiway.
int in_the_way(const World& w, const real::Airfields& fields) {
    constexpr double kHalf = 7;  // no strip is narrower
    int found = 0;
    for (int z = w.z0(); z < w.z0() + region_size; ++z) {
        for (int x = w.x0(); x < w.x0() + region_size; ++x) {
            const real::Metres p{x + 0.5, z + 0.5};
            const auto on = [&](const real::AirStrip& s) {
                for (std::size_t i = 0; (s.kind == real::StripKind::runway || s.kind == real::StripKind::taxiway) && i + 1 < s.points.size(); ++i) {
                    const real::Metres a = s.points[i], b = s.points[i + 1];
                    const double ax = b.x - a.x, az = b.z - a.z, square = std::max(1e-9, ax * ax + az * az), t = ((p.x - a.x) * ax + (p.z - a.z) * az) / square;
                    if (t >= 0 && t <= 1 && std::hypot(p.x - a.x - t * ax, p.z - a.z - t * az) < kHalf) {
                        return true;
                    }
                }
                return false;
            };
            bool wood = false;
            for (int y = w.bottom(); y < w.top() && !wood; ++y) {
                const std::string_view s = w.state(w.get(x, y, z));
                wood = s.contains("_wood[") || s.contains("_log[") || s.contains("_fence[");
            }
            found += wood && std::ranges::any_of(fields.strips, on) ? 1 : 0;
        }
    }
    return found;
}

// The highest block that is not air, water or a plant.
int top_of(const World& w, int x, int z) {
    for (int y = w.top() - 1; y > w.bottom(); --y) {
        if (const BlockId b = w.get(x, y, z); b != air) {
            const std::string_view s = w.state(b);
            if (!s.contains("leaves") && !s.contains("_log") && !s.contains("grass") && !s.contains("fern") && !s.contains("bush") && !s.contains("carpet") && !s.contains("wool")) {
                return y;
            }
        }
    }
    return w.bottom();
}

struct Built {
    std::unique_ptr<World> world;
    double seconds = 0;
};
Built built(const std::filesystem::path& tiles, int x, int z) {
    const real::Tile tile = real::load_tile(tiles, x, z);
    const real::Span span = real::span_of(tile);
    Built out{std::make_unique<World>(x, z, span.bottom, span.top)};
    const auto start = std::chrono::steady_clock::now();
    real::build_real_region(*out.world, tile, real::load_lines(tiles, x, z));
    out.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    return out;
}

void check(const std::filesystem::path& tiles, int rx, int rz) {
    if (!real::has_tile(tiles, rx, rz)) {
        std::println("region {},{}: no tile", rx, rz);
        return;
    }
    const Built here = built(tiles, rx, rz);
    constexpr double kTime = 5;  // seconds
    std::println("region {},{}: {:.1f} s", rx, rz, here.seconds);
    problems += here.seconds > kTime ? 1 : 0;
    for (const std::string& full : here.world->palette().states()) {
        const std::string_view s = std::string_view(full).substr(std::string_view("minecraft:").size());
        if (((s.contains("copper") || s.contains("lightning_rod")) && !s.starts_with("waxed_")) || s.contains("concrete_powder") || s.contains("farmland") || s == "gravel") {
            std::println("  changes by itself: {}", s);
            ++problems;
        }
    }
    if (const auto fields = real::load_lines(tiles, rx, rz).airfields) {
        const int blocked = in_the_way(*here.world, *fields);
        std::println("  {} columns of runways with a tree or a fence", blocked);
        problems += blocked > 0 ? 1 : 0;
    }
    // Steps higher than a storey between neighbouring columns: at the border not many more than just inside it.
    constexpr int kStep = 3, kInside = 24, kSpare = 14;
    for (const Dir d : {Dir::east, Dir::south}) {
        if (!real::has_tile(tiles, rx + dx(d), rz + dz(d))) {
            continue;
        }
        const Built there = built(tiles, rx + dx(d), rz + dz(d));
        const auto jumps = [&](int line) {
            int n = 0;
            for (int a = 0; a < region_size; ++a) {
                const int x = here.world->x0() + (d == Dir::east ? line : a), z = here.world->z0() + (d == Dir::east ? a : line);
                const World& next = line + 1 < region_size ? *here.world : *there.world;
                n += std::abs(top_of(*here.world, x, z) - top_of(next, x + dx(d), z + dz(d))) > kStep ? 1 : 0;
            }
            return n;
        };
        int most = 0;
        for (int line = region_size - 1 - kInside; line < region_size - 1; ++line) {
            most = std::max(most, jumps(line));
        }
        const int border = jumps(region_size - 1);
        std::println("  {} border: {} steps, inside at most {}", name_of(d), border, most);
        problems += border > most + kSpare ? 1 : 0;
    }
}

// A short fence from house to house is a gate that one can walk through, also where the fence jogs; one with an open end has none.
void short_fences_are_gates() {
    real::Tile tile;
    tile.land.assign(static_cast<std::size_t>(real::kTileSide) * real::kTileSide, 10.0F);
    const auto house = [&](std::int64_t id, double x0, double z0, double x1, double z1) {
        real::Building b;
        b.id = id, b.height = 6, b.sort = "house";
        b.outline.outer = {{x0, z0}, {x1, z0}, {x1, z1}, {x0, z1}};
        tile.buildings.push_back(b);
    };
    house(1, 100, 100, 120, 130);
    house(2, 128, 100, 150, 130);
    real::TileLines lines;
    const auto fence = [&](real::Line points) {
        real::MapLine line;
        line.id = static_cast<std::int64_t>(lines.lines.size()) + 1;
        line.kind = real::LineKind::fence;
        line.ground.assign(points.size(), 10.0F);
        line.points = std::move(points);
        lines.lines.push_back(std::move(line));
    };
    fence({{120.5, 104.4}, {127.5, 105.6}});  // from wall to wall, with a jog in the middle
    fence({{120.5, 120.5}, {127.5, 120.5}});  // the same, straight
    fence({{110.5, 130.5}, {110.5, 139.5}});  // from a wall into the open
    const real::Survey s = real::survey(tile);
    const real::Ground g = real::shape_ground(s);
    const real::Span span = real::span_of(tile);
    World w(0, 0, span.bottom, span.top);
    real::build_lines(w, g, lines);
    const auto gates = [&](int x0, int z0, int x1, int z1, bool passable) {
        int found = 0;
        for (int z = z0; z <= z1; ++z) {
            for (int x = x0; x <= x1; ++x) {
                const int y = g.y_on(x, z);
                if (w.state(w.get(x, y, z)).contains("_fence_gate")) {
                    ++found;
                    CHECK(!passable || (w.get(x, y, z - 1) == air && w.get(x, y, z + 1) == air && w.get(x, y + 1, z) == air));
                }
            }
        }
        return found;
    };
    CHECK(gates(119, 102, 129, 108, true) == 1);
    CHECK(gates(119, 118, 129, 123, true) == 1);
    CHECK(gates(105, 128, 115, 142, false) == 0);
    CHECK(w.state(w.get(110, g.y_on(110, 135), 135)).contains("oak_fence"));
}

// The map gives Sacred Heart Cathedral 13 m, its spire has 86.6: the region must reach high enough for all of it.
void spire_is_whole(const std::filesystem::path& tiles) {
    constexpr int kX = -77630, kZ = -107387, kAround = 4, kLeast = 82;
    const int rx = real::column(kX / static_cast<double>(region_size)), rz = real::column(kZ / static_cast<double>(region_size));
    if (!real::has_tile(tiles, rx, rz)) {
        std::println("Sacred Heart Cathedral: no tile");
        return;
    }
    const real::Tile tile = real::load_tile(tiles, rx, rz);
    const Built here = built(tiles, rx, rz);
    int top = 0;
    for (int z = kZ - kAround; z <= kZ + kAround; ++z) {
        for (int x = kX - kAround; x <= kX + kAround; ++x) {
            top = std::max(top, top_of(*here.world, x, z));
        }
    }
    const double high = top - real::kSea - static_cast<double>(real::survey(tile).land.at(kX, kZ));
    std::println("Sacred Heart Cathedral is {:.0f} m high", high);
    problems += high < kLeast ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
    numbers();
    files();
    short_fences_are_gates();
    const char* folder = std::getenv("TILES");
    const std::filesystem::path tiles = folder != nullptr ? std::filesystem::path(folder) : std::filesystem::path(PROJECT_DIR) / "data/tiles";
    std::vector<std::pair<int, int>> regions{{-93, 83}, {-94, 84}, {-26, -30}, {-26, -29}, {-28, -29}, {-89, -358}, {-152, -143}, {255, 213}};
    if (argc > 1) {
        regions.clear();
    }
    for (int i = 1; i < argc; ++i) {
        const std::string_view text = argv[i];
        const std::size_t comma = text.find(',');
        int x = 0, z = 0;
        CHECK(comma != text.npos && std::from_chars(text.data(), text.data() + comma, x).ec == std::errc{} && std::from_chars(text.data() + comma + 1, text.data() + text.size(), z).ec == std::errc{});
        regions.emplace_back(x, z);
    }
    for (const auto& [x, z] : regions) {
        check(tiles, x, z);
    }
    if (argc == 1) {
        spire_is_whole(tiles);
    }
    std::println("towns_test: {} problems", problems);
    return problems == 0 ? 0 : 1;
}

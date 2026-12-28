// The country: runways carry the right numbers, and whole regions away from the city meet at their borders, hold no block that
// changes by itself and are built in time. Without arguments: the airport, Geelong's waterfront and some towns.
// With "X,Z" ones: those regions, each with its neighbours to the east and south. TILES names another folder of tiles.
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <print>
#include <string>
#include <vector>

#include "check.hpp"
#include "real/airfields.hpp"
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

}  // namespace

int main(int argc, char** argv) {
    numbers();
    const char* folder = std::getenv("TILES");
    const std::filesystem::path tiles = folder != nullptr ? std::filesystem::path(folder) : std::filesystem::path(PROJECT_DIR) / "data/tiles";
    std::vector<std::pair<int, int>> regions{{-93, 83}, {-94, 84}, {-26, -30}, {-26, -29}, {-28, -29}, {-89, -358}, {-152, -143}};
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
    std::println("towns_test: {} problems", problems);
    return problems == 0 ? 0 : 1;
}

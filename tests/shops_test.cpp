// Every shop, cafe and bank with a name in the map has a sign with that name in the finished region, as it goes to the
// server. Skipped (77) where there are no tiles.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <print>
#include <set>

#include "check.hpp"
#include "core/extras.hpp"
#include "real/whole_tile.hpp"
#include "real/lines.hpp"
#include "real/region.hpp"
#include "real/site.hpp"
#include "real/span.hpp"

namespace {

constexpr int kSkipped = 77;
// Shops that cannot have one, and why.
const std::set<std::string> kWithout{"Yarra Botanica"};  // a bar afloat on the river; the map has no outline for it

// Whoever goes through a gate in Flinders Street's hall can walk about behind it and falls onto no track within 5 blocks.
void nobody_falls_behind_gates(World& world) {
    const BlockId post = world.id("smooth_stone"), leaf = world.id("lime_stained_glass_pane");
    int posts = 0, drops = 0;
    const auto is = [&](int x, int y, int z, BlockId b) { return world.inside(x, y, z) && (world.get(x, y, z) == b || (b == leaf && world.state(world.get(x, y, z)).starts_with("minecraft:lime_stained_glass_pane"))); };
    const auto open = [&](int x, int y, int z) { return world.get(x, y, z) == air && world.get(x, y + 1, z) == air; };
    for (int z = 8; z < 130; ++z) {
        for (int x = -90; x < -8; ++x) {
            for (int y = 4; y < 14; ++y) {
                if (!is(x, y, z, post) || !is(x, y + 1, z, post) || !is(x, y + 2, z, leaf)) {
                    continue;
                }
                ++posts;
                // The gate's post stands on the floor, and feet are where it begins.
                for (int back = 1; back <= 4; ++back) {
                    const int px = static_cast<int>(std::floor(x + 0.5 - 0.88 * back)), pz = static_cast<int>(std::floor(z + 0.5 + 0.47 * back));
                    if (!open(px, y, pz)) {
                        continue;
                    }
                    for (const Dir d : all_dirs) {
                        const int nx = px + dx(d), nz = pz + dz(d);
                        drops += world.get(px, y - 1, pz) != air && open(nx, y, nz) && world.get(nx, y - 1, nz) == air && world.get(nx, y - 2, nz) == air ? 1 : 0;
                    }
                }
            }
        }
    }
    std::println("Flinders Street: {} columns of gate posts, {} drops behind them", posts, drops);
    CHECK(posts >= 12 && drops == 0);
}

}  // namespace

int main() {
    const std::filesystem::path tiles = std::filesystem::path(PROJECT_DIR) / "data/tiles";
    int looked_at = 0, missing = 0, named = 0;
    // The four regions round Flinders Street Station, Sydney Road in Brunswick, Chadstone.
    std::set<std::string> known;
    for (const auto& [rx, rz] : {std::pair{0, -1}, std::pair{0, 0}, std::pair{-1, -1}, std::pair{-1, 0}, std::pair{-3, -11}, std::pair{21, 11}}) {
        if (!real::has_tile(tiles, rx, rz)) {
            continue;
        }
        ++looked_at;
        const real::Tile tile = real::load_whole_tile(tiles, rx, rz);
        const real::Span span = real::span_of(tile);
        World world(rx, rz, span.bottom, span.top);
        real::build_real_region(world, tile, real::load_lines(tiles, rx, rz));
        if (rx == -1 && rz == 0) {
            nobody_falls_behind_gates(world);
        }
        // What the server is told, not what was meant.
        std::set<std::array<std::string, 4>> texts;
        for (const PlacedExtra& e : extras_of(world)) {
            if (const auto* text = std::get_if<SignText>(&e.what)) {
                texts.insert(text->front.lines);
            }
        }
        const auto signs = real::built::signs_of_shops(world, tile);
        int inside = 0, far = 0;
        const int before = missing, named_before = named;
        for (std::size_t n = 0; n < tile.spots.size(); ++n) {
            const real::Spot& s = tile.spots[n];
            const int x = static_cast<int>(std::floor(s.at.x)), z = static_cast<int>(std::floor(s.at.z));
            if (!real::built::wants_a_sign(s) || !world.inside(x, world.bottom(), z)) {
                continue;
            }
            if (kWithout.contains(s.name)) {
                std::println("left out: {}", s.name);
                continue;
            }
            ++named;
            if (!signs[n] || !texts.contains(real::built::sign_of(s.name).front.lines)) {
                ++missing;
                std::println("no sign: {} at {}, {}", s.name, x, z);
            } else {
                known.insert(s.name);
                far += std::hypot(signs[n]->x - x, signs[n]->z - z) > 15 ? 1 : 0;
                inside += std::ranges::any_of(tile.buildings, [&](const real::Building& b) { return real::built::holds(b.outline, signs[n]->x + 0.5, signs[n]->z + 0.5); }) ? 1 : 0;
                if (s.name == "City Hatters" || s.name == "Regent Theatre" || s.name == "Riverland Bar") {
                    std::println("{}: at {}, {}; its sign at {}, {}, {}", s.name, x, z, signs[n]->x, signs[n]->y, signs[n]->z);
                }
            }
        }
        std::println("region {},{}: {} of {} named shops have their sign, {} of them inside a building, {} more than 15 blocks off", rx, rz, named - named_before - (missing - before), named - named_before, inside, far);
    }
    if (looked_at == 0) {
        std::println("no tiles here");
        return kSkipped;
    }
    std::println("{} of {} shops without a sign in {} regions", missing, named, looked_at);
    if (looked_at == 6) {
        for (const char* name : {"City Hatters", "Regent Theatre", "Riverland Bar"}) {
            CHECK(known.contains(name));
        }
    }
    return missing == 0 && named > 0 ? 0 : 1;
}

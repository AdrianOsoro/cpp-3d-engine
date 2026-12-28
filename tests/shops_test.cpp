// Every shop, cafe and bank with a name in the map has a sign with that name in the finished region, as it goes to the
// server. Skipped (77) where there are no tiles.
#include <filesystem>
#include <print>
#include <set>

#include "core/extras.hpp"
#include "real/lines.hpp"
#include "real/region.hpp"
#include "real/site.hpp"
#include "real/span.hpp"

namespace {

constexpr int kSkipped = 77;

}  // namespace

int main() {
    const std::filesystem::path tiles = std::filesystem::path(PROJECT_DIR) / "data/tiles";
    int looked_at = 0, missing = 0, named = 0;
    // Flinders Street from both sides, Sydney Road in Brunswick, Chadstone.
    for (const auto& [rx, rz] : {std::pair{0, -1}, std::pair{-1, -1}, std::pair{-3, -11}, std::pair{21, 11}}) {
        if (!real::has_tile(tiles, rx, rz)) {
            continue;
        }
        ++looked_at;
        const real::Tile tile = real::load_tile(tiles, rx, rz);
        const real::Span span = real::span_of(tile);
        World world(rx, rz, span.bottom, span.top);
        real::build_real_region(world, tile, real::load_lines(tiles, rx, rz));
        // What the server is told, not what was meant.
        std::set<std::array<std::string, 4>> texts;
        for (const PlacedExtra& e : extras_of(world)) {
            if (const auto* text = std::get_if<SignText>(&e.what)) {
                texts.insert(text->front.lines);
            }
        }
        for (const real::Spot& s : tile.spots) {
            const int x = static_cast<int>(std::floor(s.at.x)), z = static_cast<int>(std::floor(s.at.z));
            if (!real::built::wants_a_sign(s) || !world.inside(x, world.bottom(), z)) {
                continue;
            }
            ++named;
            if (!real::built::has_sign(world, s) || !texts.contains(real::built::sign_of(s.name).front.lines)) {
                ++missing;
                std::println("no sign: {} at {}, {}", s.name, x, z);
                for (const auto& [at, what] : world.written()) {  // what stands where it was written
                    const auto* text = std::get_if<SignText>(&what);
                    if (text != nullptr && text->front.lines == real::built::sign_of(s.name).front.lines) {
                        std::println("  written at {}, {}, {}, where now stands {}", at.x, at.y, at.z, world.state(world.get(at.x, at.y, at.z)));
                    }
                }
            }
        }
    }
    if (looked_at == 0) {
        std::println("no tiles here");
        return kSkipped;
    }
    std::println("{} of {} shops without a sign in {} regions", missing, named, looked_at);
    return missing == 0 && named > 0 ? 0 : 1;
}

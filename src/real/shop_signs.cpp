// Every shop the map names has its name on a wall. Most got it with their door; this finds the rest, such as those on a
// second front, upstairs or deep in a block, and hangs a sign on the nearest wall, on the street side if there is one.
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "real/site.hpp"

namespace real::built {

namespace {

constexpr int kReach = 38;       // how far from its place in the map a sign is hung
constexpr double kReadable = 40;  // and how far off it still counts as that shop's
constexpr double kIndoors = 12;  // a wall outside this much further away is still better

bool carries_a_sign(std::string_view state) {
    if (state == "minecraft:air") {
        return false;
    }
    for (const std::string_view thin : {"pane", "sign", "door", "fence", "wall[", "slab", "stairs", "carpet", "bars", "chain", "lantern", "button", "plate", "leaves", "rail", "pot", "candle", "cake", "water", "azalea", "grass[", "fern", "torch", "campfire", "banner", "rod", "barrel", "lever", "glazed", "vine", "flower", "cauldron", "tulip", "daisy", "bed["}) {
        if (state.contains(thin)) {
            return false;
        }
    }
    return true;
}

struct Place {
    int x, y, z;
    Dir out;
};

std::optional<Place> nearest_wall(const World& world, const Tile& tile, const Field& field, int sx, int sz) {
    std::optional<Place> best;
    double least = 1e9;
    for (int z = std::max(world.z0(), sz - kReach); z <= std::min(world.z0() + region_size - 1, sz + kReach); ++z) {
        for (int x = std::max(world.x0(), sx - kReach); x <= std::min(world.x0() + region_size - 1, sx + kReach); ++x) {
            const bool indoors = field.owner(x, z) != -1;
            const double far = std::hypot(x - sx, z - sz), off = far + (indoors ? kIndoors : 0);
            if (far > kReach || off >= least || field.street(x, z) < 0.5F) {
                continue;
            }
            const int ground = ground_y(tile, x, z);
            for (int y = ground + 3; y <= ground + 5; ++y) {
                const double worth = off + (y - ground - 3) * 0.6;
                if (worth >= least || !world.inside(x, y, z) || world.get(x, y, z) != air || world.get(x, y - 1, z) != air) {
                    continue;
                }
                for (const Dir out : all_dirs) {
                    const int wx = x - dx(out), wz = z - dz(out);
                    if (world.inside(wx, y, wz) && field.owner(wx, wz) != -1 && carries_a_sign(world.state(world.get(wx, y, wz)))) {
                        least = worth;
                        best = Place{x, y, z, out};
                        break;
                    }
                }
            }
        }
    }
    return best;
}

}  // namespace

bool wants_a_sign(const Spot& s) { return (s.kind == SpotKind::shop || s.kind == SpotKind::food || s.kind == SpotKind::bank) && s.name.find_first_not_of(" '") != s.name.npos; }

// Each sign serves one shop: two branches of a chain in the same block each need their own.
std::vector<std::optional<Vec3>> signs_of_shops(const World& world, const Tile& tile) {
    std::map<std::array<std::string, 4>, std::vector<Vec3>> hanging;
    for (const auto& [at, what] : world.written()) {
        const auto* text = std::get_if<::SignText>(&what);
        if (text != nullptr && world.state(world.get(at.x, at.y, at.z)).contains("sign")) {
            hanging[text->front.lines].push_back(at);
        }
    }
    std::vector<std::optional<Vec3>> found(tile.spots.size());
    for (std::size_t n = 0; n < tile.spots.size(); ++n) {
        const Spot& s = tile.spots[n];
        const int x = static_cast<int>(std::floor(s.at.x)), z = static_cast<int>(std::floor(s.at.z));
        if (!wants_a_sign(s) || !world.inside(x, world.bottom(), z)) {
            continue;
        }
        const auto same = hanging.find(sign_of(s.name).front.lines);
        if (same == hanging.end() || same->second.empty()) {
            continue;
        }
        const auto off = [&](const Vec3& at) { return std::hypot(at.x - x, at.z - z); };
        const auto best = std::ranges::min_element(same->second, {}, off);
        if (off(*best) <= kReadable) {
            found[n] = *best;
            same->second.erase(best);
        }
    }
    return found;
}

void name_shops(World& world, const Tile& tile, const Field& field) {
    const auto found = signs_of_shops(world, tile);
    for (std::size_t n = 0; n < tile.spots.size(); ++n) {
        const Spot& s = tile.spots[n];
        const int sx = static_cast<int>(std::floor(s.at.x)), sz = static_cast<int>(std::floor(s.at.z));
        if (!wants_a_sign(s) || !world.inside(sx, world.bottom(), sz) || found[n]) {
            continue;
        }
        if (const auto place = nearest_wall(world, tile, field, sx, sz)) {
            world.set(place->x, place->y, place->z, world.id("oak_wall_sign[facing=" + std::string(name_of(place->out)) + ",waterlogged=false]"));
            world.write_on(place->x, place->y, place->z, sign_of(s.name));
            continue;
        }
        // A stall in the open: a sign on the ground beside it.
        for (int k = 0; k < 81; ++k) {
            const int x = sx + (k % 9 + 4) % 9 - 4, z = sz + (k / 9 + 4) % 9 - 4, y = ground_y(tile, x, z) + 1;
            if (world.inside(x, y, z) && field.owner(x, z) == -1 && field.street(x, z) > 0.5F && world.get(x, y, z) == air && world.get(x, y - 1, z) != air && !world.state(world.get(x, y - 1, z)).contains("water")) {
                world.set(x, y, z, world.id("oak_sign[rotation=0,waterlogged=false]"));
                world.write_on(x, y, z, sign_of(s.name));
                break;
            }
        }
    }
}

}  // namespace real::built

namespace real {

void mend_shop_signs(World& world, const Tile& tile, const built::Field& field) { built::name_shops(world, tile, field); }

}  // namespace real

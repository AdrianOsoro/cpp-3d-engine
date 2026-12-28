// Every shop the map names has its name on a wall. Most got it with their door; this finds the rest, such as those on a
// second front, upstairs or deep in a block, and hangs a sign on the nearest wall, on the street side if there is one.
#include <algorithm>
#include <cmath>
#include <optional>

#include "real/site.hpp"

namespace real::built {

namespace {

constexpr int kReach = 40;       // how far from its place in the map a sign may hang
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
            const double off = std::hypot(x - sx, z - sz) + (indoors ? kIndoors : 0);
            if (off >= least || field.street(x, z) < 0.5F) {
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

bool has_sign(const World& world, const Spot& s) {
    const auto wanted = sign_of(s.name).front.lines;
    const int sx = static_cast<int>(std::floor(s.at.x)), sz = static_cast<int>(std::floor(s.at.z));
    constexpr int kNear = kReach + 6;
    return std::ranges::any_of(world.written(), [&](const auto& entry) {
        const auto& [at, what] = entry;
        const auto* text = std::get_if<::SignText>(&what);
        return text != nullptr && std::abs(at.x - sx) <= kNear && std::abs(at.z - sz) <= kNear && text->front.lines == wanted && world.state(world.get(at.x, at.y, at.z)).contains("sign");
    });
}

void name_shops(World& world, const Tile& tile, const Field& field) {
    for (const Spot& s : tile.spots) {
        const int sx = static_cast<int>(std::floor(s.at.x)), sz = static_cast<int>(std::floor(s.at.z));
        if (!wants_a_sign(s) || sx < world.x0() || sz < world.z0() || sx >= world.x0() + region_size || sz >= world.z0() + region_size || has_sign(world, s)) {
            continue;
        }
        if (const auto place = nearest_wall(world, tile, field, sx, sz)) {
            world.set(place->x, place->y, place->z, world.id("oak_wall_sign[facing=" + std::string(name_of(place->out)) + ",waterlogged=false]"));
            world.write_on(place->x, place->y, place->z, sign_of(s.name));
            continue;
        }
        // A stall in the open: a sign on the ground beside it.
        for (int n = 0; n < 81; ++n) {
            const int x = sx + (n % 9 + 4) % 9 - 4, z = sz + (n / 9 + 4) % 9 - 4, y = ground_y(tile, x, z) + 1;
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

void mend_shop_signs(World& world, const Tile& tile) {
    const auto lost = [&](const Spot& s) {
        const int x = static_cast<int>(std::floor(s.at.x)), z = static_cast<int>(std::floor(s.at.z));
        return built::wants_a_sign(s) && x >= world.x0() && z >= world.z0() && x < world.x0() + region_size && z < world.z0() + region_size && !built::has_sign(world, s);
    };
    if (std::ranges::none_of(tile.spots, lost)) {
        return;
    }
    built::Field field(tile);
    for (std::size_t n = 0; n < tile.buildings.size(); ++n) {
        field.put(static_cast<int>(n), built::shape_of(tile.buildings[n].outline), tile.buildings);
    }
    built::name_shops(world, tile, field);
}

}  // namespace real

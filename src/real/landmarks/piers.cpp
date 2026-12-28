// Broad piers and jetties. The map draws them as an outline over the sea, sometimes with houses, roads and old rails on them.
#include <algorithm>
#include <cmath>

#include "real/landmarks/towns.hpp"

namespace real::built {

namespace {

bool is_pier(const Area& a) {
    return a.kind == AreaKind::plaza && (a.name.contains("Pier") || a.name.contains("Jetty") || a.name.contains("Wharf")) && a.name != "St Kilda Pier";
}
// Up to this height of the land the deck runs over it; the shore beyond is paved like any other place.
constexpr int kShore = kPierDeck - 1;

double off_line(const Way& way, double x, double z) {
    double best = 1e9;
    for (std::size_t i = 0; i + 1 < way.points.size(); ++i) {
        const Metres a = way.points[i], b = way.points[i + 1];
        const double ax = b.x - a.x, az = b.z - a.z, length = ax * ax + az * az;
        const double t = length > 0 ? std::clamp(((x - a.x) * ax + (z - a.z) * az) / length, 0.0, 1.0) : 0;
        best = std::min(best, std::hypot(x - a.x - t * ax, z - a.z - t * az));
    }
    return best;
}
int wrap(int n, int by) { return ((n % by) + by) % by; }

}  // namespace

bool on_deck(const Tile& tile, double x, double z) {
    return ground_y(tile, static_cast<int>(std::floor(x)), static_cast<int>(std::floor(z))) <= kShore &&
           std::ranges::any_of(tile.areas, [&](const Area& a) { return is_pier(a) && holds(a.outline, x, z); });
}

void lay_piers(World& world, const Tile& tile, const Field& field) {
    constexpr int kEveryPile = 6, kEveryLamp = 18, kFree = 5;
    constexpr double kGauge = 1.6;
    for (const Area& a : tile.areas) {
        if (!is_pier(a)) {
            continue;
        }
        const Frame f = frame_of(a.outline);
        const Turned t{{f.cx, f.cz}, f.ux, f.uz};
        const BlockId boards = world.id("spruce_planks"), edge = world.id("dark_oak_planks"), road = world.id("gray_concrete"), white = world.id("white_concrete"), rail = world.id("polished_deepslate"), pile = world.id("stripped_spruce_log[axis=y]"),
                      fence = world.id("spruce_fence"), post = world.id("polished_blackstone_wall"), lamp = world.id("sea_lantern");
        std::vector<const Way*> roads, rails;
        for (const Way& way : tile.ways) {
            if (way.kind == WayKind::service || way.kind == WayKind::residential) {
                roads.push_back(&way);
            } else if ((way.kind == WayKind::disused_rail || way.kind == WayKind::train) && std::ranges::any_of(way.points, [&](Metres p) { return holds(a.outline, p.x, p.z); })) {
                rails.push_back(&way);
            }
        }
        // Of a goods yard's many tracks two are left in the deck, or it would look like parquet.
        constexpr std::size_t kTracks = 2;
        std::ranges::sort(rails, {}, [](const Way* way) { return std::pair{-std::hypot(way->points.back().x - way->points.front().x, way->points.back().z - way->points.front().z), way->id}; });
        rails.resize(std::min(rails.size(), kTracks));
        each_column(world, t.c, f.half_u + f.half_v, [&](int x, int z) {
            if (ground_y(tile, x, z) > kShore || !holds(a.outline, x + 0.5, z + 0.5)) {
                return;
            }
            const double off = distance_to(a.outline.outer, x + 0.5, z + 0.5);
            const int u = static_cast<int>(std::floor(t.u(x, z))), v = static_cast<int>(std::floor(t.v(x, z)));
            const auto near = [&](const std::vector<const Way*>& ways, double low, double high) {
                return std::ranges::any_of(ways, [&](const Way* way) { const double d = off_line(*way, x + 0.5, z + 0.5); return d >= low && d < high; });
            };
            const bool sleepers = near(rails, kGauge / 2 - 0.5, kGauge / 2 + 0.5), driven = std::ranges::any_of(roads, [&](const Way* way) { return off_line(*way, x + 0.5, z + 0.5) < way->width / 2; });
            const bool parked = std::ranges::any_of(tile.areas, [&](const Area& p) { return p.kind == AreaKind::parking && holds(p.outline, x + 0.5, z + 0.5); });
            constexpr double kBay = 3, kLane = 3.4, kBayDeep = 5.5;
            const bool line = parked && !driven && wrap(u, static_cast<int>(kBay)) == 0 && near(roads, kLane, kLane + kBayDeep);
            world.set(x, kPierDeck, z, off < 1.2 ? edge : sleepers ? rail : line ? white : driven || parked ? road : boards);
            world.set(x, kPierDeck - 1, z, edge);
            const bool stands = wrap(u, kEveryPile) == 0 && (wrap(v, kEveryPile) == 0 || off < 1.2);
            for (int y = kPierDeck - 2; stands && y > world.bottom(); --y) {
                const BlockId there = world.get(x, y, z);
                if (there != air && !world.state(there).starts_with("minecraft:water")) {
                    break;
                }
                world.set(x, y, z, pile);
            }
            for (int h = 1; h <= kFree; ++h) {
                world.set(x, kPierDeck + h, z, air);
            }
            // The way ashore stays open.
            bool shore = false;
            for (const Dir d : all_dirs) {
                shore = shore || ground_y(tile, x + 3 * dx(d), z + 3 * dz(d)) > kShore;
            }
            if (off < 1 && !shore && field.owner(x, z) == -1) {
                if (wrap(u, kEveryLamp) == 0) {
                    for (int h = 1; h <= 4; ++h) {
                        world.set(x, kPierDeck + h, z, h == 4 ? lamp : post);
                    }
                } else {
                    world.set(x, kPierDeck + 1, z, fence);
                }
            }
        });
    }
}

}  // namespace real::built

// Streets win over buildings at ground level: nothing of a building stands on a lane, and where an outline of the map covers
// one, the building bridges it. The same goes for tracks: trains and trams need their room at platforms, under roofs and beside verandas.
#include <algorithm>
#include <cmath>

#include "real/lanes.hpp"
#include "real/site.hpp"
#include "real/station_ways.hpp"

namespace real::built {

namespace {

constexpr int kRoom = 5;       // blocks over the street that stay free
constexpr double kTrackHalf = 2.0;  // a train is 3.05 wide, and sways; whole steps, so that both sides are measured alike
constexpr int kUnder = 2;      // of the street itself, under its surface
constexpr double kStep = 0.5;  // finer than a block, so that no column is missed

int place_in(const World& world, int x, int z) { return (z - world.z0()) * region_size + x - world.x0(); }

}  // namespace

Passages::Passages(const World& world, const Tile& tile, const Field& field) : floor_(static_cast<std::size_t>(region_size) * region_size, kNone), track_(floor_.size(), 0) {
    const StreetPlan plan(tile);
    for (std::size_t w = 0; w < tile.ways.size(); ++w) {
        const Way& way = tile.ways[w];
        const bool track = way.kind == WayKind::train || way.kind == WayKind::tram;
        if ((way.kind > WayKind::laneway && !track) || (way.tunnel && (track || way.layer >= 0))) {
            continue;
        }
        for (double s = 0; s <= plan.length(w); s += kStep) {
            const float along = static_cast<float>(s);
            const double half = track ? kTrackHalf : plan.half_width(w, along);
            for (double side = -half; side <= half; side += kStep) {
                const Metres at = plan.place(w, along, static_cast<float>(side));
                const int x = static_cast<int>(std::floor(at.x)), z = static_cast<int>(std::floor(at.z));
                if (x < world.x0() || z < world.z0() || x >= world.x0() + region_size || z >= world.z0() + region_size) {
                    continue;
                }
                // Drives lead into garages and loading docks.
                if (way.kind == WayKind::service && field.owner(x, z) != -1) {
                    continue;
                }
                int& floor = floor_[static_cast<std::size_t>(place_in(world, x, z))];
                const int y = static_cast<int>(std::ceil(plan.surface(w, along, static_cast<float>(side)))) - 1;
                track_[static_cast<std::size_t>(place_in(world, x, z))] |= track ? 1 : 0;
                floor = floor == kNone ? y : std::max(floor, y);
            }
        }
    }
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            if (const int y = floor_at(world, x, z); y != kNone) {
                for (int h = -kUnder; h <= kRoom; ++h) {
                    before_.push_back(world.get(x, y + h, z));
                }
            }
        }
    }
}

int Passages::floor_at(const World& world, int x, int z) const {
    const bool inside = x >= world.x0() && z >= world.z0() && x < world.x0() + region_size && z < world.z0() + region_size;
    return inside ? floor_[static_cast<std::size_t>(place_in(world, x, z))] : kNone;
}

void Passages::clear(World& world, const Tile& tile, const Field& field, const PlatformFloors& platforms) const {
    const BlockId wall = world.id("stone_bricks"), ceiling = world.id("smooth_stone"), lamp = world.id("sea_lantern");
    std::size_t next = 0;
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            const int y = floor_at(world, x, z);
            if (y == kNone) {
                continue;
            }
            const int lid = platforms.under_hall(x, z) ? kHallFloor : world.top();
            for (int h = -kUnder; h <= kRoom; ++h, ++next) {
                if (y + h < lid) {
                    world.set(x, y + h, z, before_[next]);
                }
            }
            const bool covered = field.owner(x, z) != -1;
            // Platforms and their roofs stay open towards the track.
            if (track_[static_cast<std::size_t>(place_in(world, x, z))] != 0 && covered) {
                const std::string& sort = tile.buildings[static_cast<std::size_t>(field.owner(x, z))].sort;
                if (sort == "train_station" || sort == "tram_stop" || sort == "platform" || sort == "roof") {
                    continue;
                }
            }
            if (!covered || world.get(x, y + kRoom + 1, z) == air) {
                if (!covered || world.get(x, y + kRoom + 2, z) == air) {
                    continue;  // open to the sky, or a roof higher up
                }
            }
            constexpr int kLampEvery = 6;
            world.set(x, y + kRoom + 1, z, (x + z) % kLampEvery == 0 && (x - z) % kLampEvery == 0 ? lamp : ceiling);
            // The rooms it cuts through get a wall towards the street.
            for (const Dir d : all_dirs) {
                const int bx = x + dx(d), bz = z + dz(d);
                if (field.owner(bx, bz) == -1 || floor_at(world, bx, bz) != kNone) {
                    continue;
                }
                for (int h = 1; h <= kRoom; ++h) {
                    world.set_if_air(bx, y + h, bz, wall);
                }
            }
        }
    }
}

}  // namespace real::built

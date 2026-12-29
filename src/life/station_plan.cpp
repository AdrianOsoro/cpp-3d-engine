#include "life/station_plan.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

#include "life/rail_net.hpp"
#include "real/tile.hpp"

namespace {

constexpr int kReach = 130, kFlinders = 235;  // blocks round a station's place; Flinders Street is much larger than the others
constexpr int kDeepest = 40, kHighest = 12;   // from the bare land there
constexpr double kOffTheTrack = 2.1;          // nobody stands nearer to a track's middle

// Tops of these are no floor.
bool is_floor(std::string_view state) {
    constexpr std::array<std::string_view, 17> kNot{"fence", "wall", "pane", "iron_bars", "leaves", "water", "lava", "lantern", "chain", "sign", "torch", "button", "rail", "flower", "bush", "trapdoor", "candle"};
    return std::ranges::none_of(kNot, [&](std::string_view word) { return state.contains(word); });
}

}  // namespace

StationPlan plan_stations(const real::Tile& tile, const World& built) {
    StationPlan plan;
    std::vector<bool> on_track(static_cast<std::size_t>(region_size) * region_size, false);
    std::vector<float> rail_at(on_track.size(), 0);
    const auto index = [&](int x, int z) { return static_cast<std::size_t>(z - built.z0()) * region_size + static_cast<std::size_t>(x - built.x0()); };
    const auto inside = [&](int x, int z) { return x >= built.x0() && z >= built.z0() && x < built.x0() + region_size && z < built.z0() + region_size; };
    const auto stations = [&](const real::Spot& s) { return s.kind == real::SpotKind::station && !s.name.empty(); };
    if (std::ranges::none_of(tile.spots, stations)) {
        return plan;
    }
    for (const RailPlan::Track& track : plan_rails(tile).tracks) {
        for (const Spot& p : track.points) {
            for (int dx = -3; dx <= 3 && !std::isnan(p.y); ++dx) {
                for (int dz = -3; dz <= 3; ++dz) {
                    const int x = static_cast<int>(std::floor(p.x)) + dx, z = static_cast<int>(std::floor(p.z)) + dz;
                    if (inside(x, z) && std::hypot(x + 0.5 - p.x, z + 0.5 - p.z) < kOffTheTrack) {
                        on_track[index(x, z)] = true;
                        rail_at[index(x, z)] = static_cast<float>(p.y);
                    }
                }
            }
        }
    }
    for (const real::Spot& s : tile.spots) {
        if (!stations(s)) {
            continue;
        }
        const int reach = s.name == "Flinders Street" ? kFlinders : kReach, mx = static_cast<int>(std::floor(s.at.x)), mz = static_cast<int>(std::floor(s.at.z));
        StationPlan::Floors f;
        f.station = s.name;
        f.at = {s.at.x, static_cast<double>(tile.height(mx, mz)), s.at.z};
        f.x0 = std::max(mx - reach, built.x0());
        f.z0 = std::max(mz - reach, built.z0());
        f.width = std::min(mx + reach, built.x0() + region_size) - f.x0;
        f.depth = std::min(mz + reach, built.z0() + region_size) - f.z0;
        if (f.width <= 0 || f.depth <= 0) {
            continue;
        }
        f.feet.assign(static_cast<std::size_t>(f.width) * static_cast<std::size_t>(f.depth) * StationPlan::kLevels, StationPlan::kNone);
        for (int z = f.z0; z < f.z0 + f.depth; ++z) {
            for (int x = f.x0; x < f.x0 + f.width; ++x) {
                const int land = static_cast<int>(std::lround(tile.height(x, z)));
                std::size_t level = (static_cast<std::size_t>(z - f.z0) * static_cast<std::size_t>(f.width) + static_cast<std::size_t>(x - f.x0)) * StationPlan::kLevels;
                const std::size_t end = level + StationPlan::kLevels;
                for (int y = std::max(built.bottom(), land - kDeepest); y <= land + kHighest && level < end; ++y) {
                    if (!built.inside(x, y + 2, z) || built.get(x, y, z) == air || built.get(x, y + 1, z) != air || built.get(x, y + 2, z) != air) {
                        continue;
                    }
                    const std::string& state = built.state(built.get(x, y, z));
                    const bool stair = state.contains("_stairs[") && state.contains("half=bottom");
                    const int feet = 2 * y + (stair || state.contains("_slab[type=bottom") ? 1 : 2);
                    const bool rails = on_track[index(x, z)] && std::abs(feet / 2.0 - static_cast<double>(rail_at[index(x, z)])) < 2.5;
                    if (is_floor(state) && !rails) {
                        f.feet[level++] = StationPlan::floor(feet, stair);
                    }
                }
            }
        }
        plan.stations.push_back(std::move(f));
    }
    return plan;
}

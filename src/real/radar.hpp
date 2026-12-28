// How the land of a tile compares with the radar's own heights: for the tests and for check_tiles.
#pragma once

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

#include "real/land.hpp"
#include "real/shapes.hpp"

namespace real {

inline constexpr float kRadarOff = 15;          // more metres than this from the radar need a reason
inline constexpr double kRadarFromWater = 200;  // nearer than this to water the land is drawn otherwise on purpose

inline bool is_wet(const Area& a) {
    return a.kind == AreaKind::sea || a.kind == AreaKind::lake || a.kind == AreaKind::river || a.kind == AreaKind::swimming_pool || a.kind == AreaKind::wetland;
}

struct Radar {
    explicit Radar(const std::filesystem::path& heights) : land(heights, {}, [](LandHints&) {}) {}
    Land land;
    std::mutex lock;
    std::map<std::pair<int, int>, std::shared_ptr<const std::vector<std::int16_t>>> files;

    const std::vector<std::int16_t>& file(int lat, int lon) {
        const std::lock_guard guard(lock);
        auto& found = files[{lat, lon}];
        if (!found) {
            found = land.degree(lat, lon);
        }
        return *found;
    }
    // The lowest and the highest of the nine heights round a place.
    std::optional<std::pair<float, float>> round(Degrees at) {
        const int lat = static_cast<int>(std::floor(at.lat)), lon = static_cast<int>(std::floor(at.lon));
        const auto& heights = file(lat, lon);
        if (heights.empty()) {
            return std::nullopt;
        }
        const int row = static_cast<int>(std::lround((lat + 1 - at.lat) * 3600)), column = static_cast<int>(std::lround((at.lon - lon) * 3600));
        std::pair<float, float> all{1e9f, -1e9f};
        for (int r = std::max(0, row - 1); r <= std::min(3600, row + 1); ++r) {
            for (int c = std::max(0, column - 1); c <= std::min(3600, column + 1); ++c) {
                const float h = heights[static_cast<std::size_t>(r) * 3601 + static_cast<std::size_t>(c)];
                if (h < -500) {
                    return std::nullopt;
                }
                all = {std::min(all.first, h), std::max(all.second, h)};
            }
        }
        return all;
    }
};

inline bool near_water(const Tile& tile, Metres p) {
    return std::ranges::any_of(tile.areas, [&](const Area& a) {
        return is_wet(a) && box_of(a.outline.outer).wider(kRadarFromWater).holds(p) &&
               (inside(a.outline, p) || distance_to_line(p, a.outline.outer) < kRadarFromWater || std::ranges::any_of(a.outline.holes, [&](const Line& h) { return distance_to_line(p, h) < kRadarFromWater; }));
    });
}

// By how much the land at a place is higher or lower than all the radar's heights round it; 0 if it is among them or unknown.
inline float off_radar(Radar& radar, const Tile& tile, Metres p) {
    const auto heights = radar.round(Projection::to_degrees(p));
    if (!heights) {
        return 0;
    }
    const float land = tile.height(static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.z)));
    return land < heights->first ? land - heights->first : land > heights->second ? land - heights->second : 0;
}

}  // namespace real

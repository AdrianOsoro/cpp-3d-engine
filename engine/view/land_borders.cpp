#include "engine/view/land_borders.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string_view>

namespace engine {

namespace {

Place place(Int3 p) { return {static_cast<double>(p.x), static_cast<double>(p.y), static_cast<double>(p.z)}; }

// As seen from above; 0 inside.
double distance(const WorldLoader::LandPart& part, Place from) {
    const Place low = place(part.low), high = place(part.high);
    return std::hypot(std::max({low.x - from.x, from.x - high.x, 0.0}), std::max({low.z - from.z, from.z - high.z, 0.0}));
}

}  // namespace

void LandBorders::draw(const WorldLoader& loader, const Camera& camera, DebugLines& lines) {
    loader.list_parts(regions_, columns_);
    const auto known = [](const WorldLoader::LandPart& part) { return part.low.y < part.high.y; };
    // What nobody knows the height of yet is shown as high as all the rest together, or as a band at the eye.
    const int eye = static_cast<int>(std::floor(camera.eye.y));
    int lowest = eye + 16, highest = eye - 16;
    for (const WorldLoader::LandPart& region : regions_) {
        if (known(region)) {
            lowest = std::min(lowest, region.low.y);
            highest = std::max(highest, region.high.y);
        }
    }
    if (lowest >= highest) {
        lowest = eye - 16;
        highest = eye + 16;
    }
    const auto box = [&](const WorldLoader::LandPart& part, Colour colour) {
        const Int3 low{part.low.x, known(part) ? part.low.y : lowest, part.low.z}, high{part.high.x, known(part) ? part.high.y : highest, part.high.z};
        lines.box(place(low), place(high), colour, true);
    };

    for (const WorldLoader::LandPart& column : columns_) {
        if (column.coming) {
            box(column, kComing);
        } else if (column.level == 0 && distance(column, camera.eye) < kNear) {
            const int reach = static_cast<int>(kNear);
            for (int y = std::max(column.low.y, floor_div(eye - reach, kSectionEdge) * kSectionEdge); y < std::min(column.high.y, eye + reach); y += kSectionEdge) {
                lines.box(place({column.low.x, y, column.low.z}), place({column.high.x, y + kSectionEdge, column.high.z}), kSection);
            }
        }
    }
    for (const WorldLoader::LandPart& region : regions_) {
        const Colour colour = region.coming ? kComing : kRegion;
        box(region, colour);
        if (distance(region, camera.eye) < kNumbers) {
            std::array<char, 32> words{};
            const int length = std::snprintf(words.data(), words.size(), "%d %d", region.low.x / kRegionEdge, region.low.z / kRegionEdge);
            const double middle = kRegionEdge / 2.0;
            lines.text({region.low.x + middle, camera.eye.y + 40, region.low.z + middle}, {words.data(), static_cast<std::size_t>(length)}, camera.right * 2, camera.up * 2, colour, true);
        }
    }
}

}  // namespace engine

#include "real/span.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <stdexcept>

namespace real {
namespace {

constexpr int kUnder = 48;   // the deepest station of the City Loop lies about 40 m down
constexpr int kAbove = 48;   // trees of unknown height, bridges, masts and spires that the map does not measure
constexpr int kAboveMeasured = 16;
constexpr int kLeastSky = 24;
constexpr int kMark = 16;    // the section under a region holds the marks of its version

int down_to_section(double y) { return static_cast<int>(std::floor(y / section_edge)) * section_edge; }
int up_to_section(double y) { return static_cast<int>(std::ceil(y / section_edge)) * section_edge; }

}  // namespace

Span span_of(const Tile& tile) {
    if (tile.land.empty()) {
        throw std::invalid_argument("a tile without land has no height");
    }
    const auto land = std::ranges::minmax(tile.land);
    const double least = land.min, most = land.max;
    if (!std::isfinite(least) || !std::isfinite(most)) {
        throw std::invalid_argument(std::format("the land of tile {},{} has a height that is not a number", tile.region_x, tile.region_z));
    }
    // Reckoned from the highest land, wherever the building or tree stands: that wastes little and is never too low.
    double tallest = kAbove;
    for (const Building& building : tile.buildings) {
        tallest = std::max(tallest, std::max<double>(building.height, height_by_hand(building)) + double{kAboveMeasured});
    }
    for (const Spot& spot : tile.spots) {
        tallest = std::max(tallest, spot.size + double{kAboveMeasured});
    }
    // The sea's surface belongs to every region, even one that is all sea bed. On the few highest summits the sky ends a
    // little lower than elsewhere, but still well above a tree or a cairn.
    const Span span{std::max(down_to_section(least + kSea - kUnder), kWorldBottom + kMark),
                    std::min(up_to_section(std::max(most, 0.0) + tallest + kSea), kWorldTop)};
    if (most + kSea + kLeastSky > span.top || least + kSea <= span.bottom) {
        throw std::out_of_range(std::format("region {},{} has land from {:.0f} to {:.0f} m, more than the world's heights from {} to {} can hold", tile.region_x,
                                            tile.region_z, least, most, kWorldBottom, kWorldTop - 1));
    }
    return span;
}

}  // namespace real

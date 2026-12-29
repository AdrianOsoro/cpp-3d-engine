#include "engine/view/loaded_land.hpp"

#include <algorithm>
#include <utility>

namespace engine {

bool LoadedLand::update(const WorldLoader& loader) {
    if (std::shared_ptr<const SolidTable> solids = loader.solids()) {
        solids_ = std::move(solids);
        hands_ = loader.hands();
    }
    std::vector<WorldLoader::NearRegion> now = loader.near_regions();
    const auto within = [](const std::vector<WorldLoader::NearRegion>& regions, const WorldLoader::NearRegion& region) {
        return std::ranges::any_of(regions, [&](const auto& other) { return other.cells == region.cells; });
    };
    bool changed = false;
    // First out, then in: a region that was loaded anew has the place of its older self.
    for (const WorldLoader::NearRegion& old : regions_) {
        if (!within(now, old)) {
            map_.remove(old.cells->box);
            changed = true;
        }
    }
    for (const WorldLoader::NearRegion& fresh : now) {
        if (!within(regions_, fresh)) {
            map_.add(fresh.columns);
            changed = true;
        }
    }
    regions_ = std::move(now);
    return changed;
}

}  // namespace engine

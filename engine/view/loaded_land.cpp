#include "engine/view/loaded_land.hpp"

#include <algorithm>
#include <utility>

namespace engine {

bool LoadedLand::update(const WorldLoader& loader) {
    if (std::shared_ptr<const SolidTable> solids = loader.solids()) {
        solids_ = std::move(solids);
        hands_ = loader.hands();
    }
    loader.near_regions(now_);
    const auto within = [](const std::vector<WorldLoader::NearRegion>& regions, const WorldLoader::NearRegion& region) {
        return std::ranges::any_of(regions, [&](const auto& other) { return other.cells == region.cells; });
    };
    bool changed = false;
    // First out, then in: a region that was loaded anew has the place of its older self.
    for (const WorldLoader::NearRegion& old : regions_) {
        if (!within(now_, old)) {
            map_.remove(old.cells->box);
            changed = true;
        }
    }
    for (const WorldLoader::NearRegion& fresh : now_) {
        if (!within(regions_, fresh)) {
            map_.add(fresh.columns);
            changed = true;
        }
    }
    regions_.swap(now_);
    now_.clear();  // or it would hold on to regions that were let go
    return changed;
}

}  // namespace engine

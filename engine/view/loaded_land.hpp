// The land that a WorldLoader holds, for whoever walks on it: the same cells, not a copy. What is not loaded yet is solid, so
// someone who is put there waits until it comes.
#pragma once

#include <memory>
#include <vector>

#include "engine/hands/hand_table.hpp"
#include "engine/physics/solids.hpp"
#include "engine/view/world_loader.hpp"
#include "engine/voxel/cell_map.hpp"

namespace engine {

class LoadedLand {
public:
    // Once in each frame, after the loader's own update. True if anything came or went.
    bool update(const WorldLoader& loader);

    // One section is new, before the loader itself knows of it. Its bytes must live until the next update().
    bool replace(Int3 section, const PackedSection& by) { return map_.replace(section, by); }

    const CellMap& cells() const { return map_; }
    const SolidTable& solids() const { return *solids_; }
    const HandTable& hands() const { return *hands_; }

private:
    CellMap map_;
    std::vector<WorldLoader::NearRegion> regions_;  // holds the cells for as long as the map points at them
    std::vector<WorldLoader::NearRegion> now_;      // empty between two updates; kept for its room
    std::shared_ptr<const SolidTable> solids_ = std::make_shared<const SolidTable>(std::vector<Look>{}, std::vector<Feel>{});
    std::shared_ptr<const HandTable> hands_ = std::make_shared<const HandTable>();
};

}  // namespace engine

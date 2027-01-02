#include "engine/cells/cells_shown.hpp"

#include "engine/render/snapshot_parts.hpp"

namespace engine {

static_assert(SnapshotPart<CellsShown>);

void CellsShown::clear() {
    pieces.clear();
    moving_casters.clear();
    casters.reset();
}

bool CellsShown::empty() const { return pieces.empty() && moving_casters.empty() && !casters; }

}  // namespace engine

// The real map for tests in which everything hangs on the steps alone: each region is planned on the spot, in the very step
// for which the test wants it, however fast this computer is.
#pragma once

#include <functional>
#include <memory>
#include <utility>

#include "kept_roads.hpp"

class SteppedRoads : public RealRoads {
public:
    // Asked in each step for each region that is still missing; without it all are there from the start.
    explicit SteppedRoads(std::shared_ptr<const KeptRoads> kept, std::function<bool(RegionKey)> is_due = {}) : RealRoads(kept->folder()), kept_(std::move(kept)), is_due_(std::move(is_due)) {}
    RoadPlan plan(RegionKey region) const override { return kept_->plan(region); }
    bool at_once() const override { return true; }
    bool is_due(RegionKey region) const override { return !is_due_ || is_due_(region); }

private:
    std::shared_ptr<const KeptRoads> kept_;
    std::function<bool(RegionKey)> is_due_;
};

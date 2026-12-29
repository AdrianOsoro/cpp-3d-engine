// Roads whose plans are kept. A plan takes seconds and is always the same for the same tile, so a test that lets many cities
// live one after the other, or side by side, works out each region once.
#pragma once

#include <exception>
#include <filesystem>
#include <future>
#include <map>
#include <mutex>
#include <utility>

#include "life/real_roads.hpp"

class KeptRoads : public RealRoads {
public:
    explicit KeptRoads(std::filesystem::path tiles) : RealRoads(tiles), folder_(std::move(tiles)) {}
    const std::filesystem::path& folder() const { return folder_; }
    void keep(RegionKey region) const { static_cast<void>(plan(region)); }  // so that it is there when it is needed
    RoadPlan plan(RegionKey region) const override {
        std::promise<RoadPlan> promise;
        std::shared_future<RoadPlan> kept;
        bool mine = false;
        {
            const std::lock_guard guard(lock_);
            if (const auto found = plans_.find(region); found != plans_.end()) {
                kept = found->second;
            } else {
                mine = true;
                kept = plans_.emplace(region, promise.get_future().share()).first->second;
            }
        }
        if (mine) {
            try {
                promise.set_value(RealRoads::plan(region));
            } catch (...) {
                promise.set_exception(std::current_exception());
            }
        }
        return kept.get();
    }

private:
    std::filesystem::path folder_;
    mutable std::mutex lock_;
    mutable std::map<RegionKey, std::shared_future<RoadPlan>> plans_;
};

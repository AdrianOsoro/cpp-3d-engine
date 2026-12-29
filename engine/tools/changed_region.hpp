// A region in which deeds are done, without a loader, meshes or saving: for tools that walk and build in files.
#pragma once

#include <map>
#include <span>

#include "engine/base/jobs.hpp"
#include "engine/change/changes.hpp"
#include "engine/voxel/cell_map.hpp"
#include "engine/voxel/region_file.hpp"

namespace tools {

class ChangedRegion {
public:
    // All must live longer.
    ChangedRegion(engine::Region& region, engine::CellMap& map, const engine::CellRules* rules, engine::Jobs& jobs) : region_(region), map_(map), rules_(rules), jobs_(jobs), box_(region.box()) {}

    // False if it was refused. A new CellReader is needed afterwards.
    bool change(const engine::Deed& deed) {
        const auto section = [&](engine::Int3 place) -> const engine::PackedSection* {
            if (const auto found = changed_.find(place); found != changed_.end()) {
                return &found->second;
            }
            return box_.contains(place) ? &region_.sections[box_.index(place)] : nullptr;
        };
        engine::Outcome outcome = do_deeds(section, rules_, std::span(&deed, 1), step_++, {}, jobs_);
        for (engine::NewSection& fresh : outcome.sections) {
            engine::PackedSection& kept = changed_[fresh.place];
            kept = std::move(fresh.cells);
            map_.replace(fresh.place, kept);
        }
        return deed.empty() || !outcome.done.empty();
    }
    // The region as it is now, for whoever makes pictures of it. The map keeps pointing at our own sections.
    const engine::Region& now() {
        for (const auto& [place, cells] : changed_) {
            region_.sections[box_.index(place)] = cells;
        }
        return region_;
    }
    std::uint64_t steps() const { return step_; }

private:
    engine::Region& region_;
    engine::CellMap& map_;
    const engine::CellRules* rules_;
    engine::Jobs& jobs_;
    engine::Box3 box_;
    std::map<engine::Int3, engine::PackedSection> changed_;  // its entries never move
    std::uint64_t step_ = 0;
};

}  // namespace tools

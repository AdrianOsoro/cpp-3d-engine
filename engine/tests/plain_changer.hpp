// Carries out deeds on a CellMap and nothing more: nothing follows, no meshes, nothing saved. The real one is LandChanges.
#pragma once

#include <memory>
#include <stdexcept>
#include <vector>

#include "engine/change/changes.hpp"
#include "engine/voxel/cell_map.hpp"

namespace small_world {

class PlainChanger {
public:
    explicit PlainChanger(engine::CellMap& map) : map_(&map) {}

    bool change(const engine::Deed& deed) {
        engine::CellReader before(*map_);
        for (const engine::Change& change : deed) {
            const engine::CellId there = before.at(change.cell);
            if (there == engine::kUnknown || (change.before != engine::kUnknown && change.before != there)) {
                return false;
            }
        }
        for (const engine::Change& change : deed) {
            const engine::Int3 section = floor_div(change.cell, engine::kSectionEdge), low = section * engine::kSectionEdge;
            engine::CellReader reader(*map_);
            auto cells = std::make_unique<engine::Cells>();
            for (int y = 0; y < engine::kSectionEdge; ++y) {
                for (int z = 0; z < engine::kSectionEdge; ++z) {
                    for (int x = 0; x < engine::kSectionEdge; ++x) {
                        (*cells)[engine::cell_index(x, y, z)] = reader.at(low + engine::Int3{x, y, z});
                    }
                }
            }
            (*cells)[engine::cell_index(change.cell.x - low.x, change.cell.y - low.y, change.cell.z - low.z)] = change.after;
            // Kept for good, because the map only points at the bytes.
            made_.push_back(std::make_unique<engine::PackedSection>(engine::PackedSection::pack(*cells)));
            if (!map_->replace(section, *made_.back())) {
                throw std::logic_error("a deed was done by half");
            }
        }
        return true;
    }

private:
    engine::CellMap* map_;
    std::vector<std::unique_ptr<engine::PackedSection>> made_;
};

}  // namespace small_world

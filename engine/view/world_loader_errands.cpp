// Asks for what is wanted: errands read regions and make meshes beside the frames.
#include <algorithm>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <utility>

#include "engine/base/profiler.hpp"
#include "engine/view/world_loader_parts.hpp"

namespace engine {

// What waits for the painter counts too, or a slow painter would let the memory fill up.
bool WorldLoader::busy() const { return state_.under_way + arrived_.size() >= rules_.errands; }

void WorldLoader::ask() {
    const Timed timed("ask for more");
    std::ranges::sort(wishes_, [](const Wish& a, const Wish& b) { return std::pair(a.urgency, a.key) < std::pair(b.urgency, b.key); });
    if (!busy()) {
        ask_kinds();
    }
    for (const Wish& wish : wishes_) {
        if (busy()) {
            return;
        }
        if (const Column& column = columns_.at(wish.key); (column.ready && !column.outdated) || column.under_way) {
            continue;  // since the list was made
        }
        bool all_there = true;
        each_region_of(wish.key, [&](const Key& key) {
            RegionSlot& slot = regions_.at(key);
            if (slot.missing || slot.levels[static_cast<std::size_t>(wish.key.level)].cells) {
                return;
            }
            all_there = false;
            if (!slot.under_way && frame_ >= slot.try_again && !busy() && may_fit(slot.refused)) {
                ask_region(key, slot);
            }
        });
        if (all_there) {
            ask_column(wish.key);
        }
    }
}

// Reads a region and works out the levels that are wanted and not there yet. Runs in an errand.
WorldLoader::NewRegion WorldLoader::load_region(Shared& shared, WorldSource& source, WorldSave* save, const Key& key, RegionLevels have, int finest) {
    const Timed timed("errand: read a region");
    NewRegion fresh{.key = key, .levels = {}, .problem = {}};
    try {
        std::optional<Region> region;
        {
            const Timed reading("file");
            region = source.load(key.x, key.z);
        }
        if (!region) {
            fresh.missing = true;
            return fresh;
        }
        if (save != nullptr) {
            save->apply_to(key.x, key.z, *region);
        }
        const Box3 box = region->box();
        constexpr int kSections = kRegionEdge / kSectionEdge;
        if (box.low.x != key.x * kSections || box.low.z != key.z * kSections || box.count.x != kSections || box.count.z != kSections) {
            throw std::runtime_error("it does not cover its own 512 by 512 metres");
        }
        // Every region has numbers of its own for its blocks; in memory one number means the same everywhere.
        std::vector<CellId> new_ids;
        std::size_t needed = 1;  // names that have to have looks: all up to the last of these
        for (const std::string& name : region->names) {
            new_ids.push_back(shared.names->number(name));
            needed = std::max(needed, new_ids.back() + std::size_t{1});
        }
        std::shared_ptr<const Kinds> kinds;
        {
            const std::scoped_lock lock(shared.mutex);
            kinds = shared.kinds;
        }
        if (!kinds || kinds->names < needed) {  // most find all they need there, and wait for nobody
            const std::scoped_lock lock(shared.kinds_mutex);
            fresh.for_all = true;
            kinds = make_kinds(shared, source, needed);
            fresh.for_all = false;
        }
        for (PackedSection& section : region->sections) {
            section = section.renumbered(new_ids);
        }
        auto finest_cells = std::make_shared<LevelCells>(finest_level(*region));
        finest_cells->waters = std::make_shared<const WaterTops>(*finest_cells, kinds->near);
        std::shared_ptr<const LevelCells> level = std::move(finest_cells);
        region.reset();
        for (int i = 0; i < kLevels; ++i) {
            const auto at = static_cast<std::size_t>(i);
            if (have[at].cells) {
                break;  // then all coarser ones are there as well
            }
            if (i > 0) {
                level = std::make_shared<const LevelCells>(coarser_level(*level, kinds->far));
            }
            if (i >= finest) {
                fresh.levels[at] = {level, level->bytes(), nullptr};
                if (i == 0) {
                    fresh.levels[at].columns = std::make_shared<const ReadyColumns>(level->box, level->sections);
                    fresh.levels[at].bytes += fresh.levels[at].columns->bytes();
                }
            }
        }
    } catch (const std::exception& error) {
        fresh.levels = {};
        fresh.problem = error.what();
    }
    return fresh;
}

void WorldLoader::ask_region(const Key& key, RegionSlot& slot) {
    slot.under_way = true;
    slot.given_up = false;
    {
        const std::scoped_lock lock(shared_->mutex);
        state_.under_way = ++shared_->under_way;
        shared_->regions.reserve(shared_->under_way + shared_->regions.size());  // so that an errand can always hand over its result
    }
    errands_.send([shared = shared_.get(), source = &source_, save = save_, key, have = slot.levels, finest = kept_from(slot.needed), given_up = &slot.given_up, rubbish = std::exchange(rubbish_, {})] {
        const bool useless = *given_up || shared->is_closing();
        NewRegion fresh = useless ? NewRegion{.key = key, .levels = {}, .problem = {}, .given_up = true} : load_region(*shared, *source, save, key, have, finest);
        {
            const std::scoped_lock lock(shared->mutex);
            shared->regions.push_back(std::move(fresh));
        }
        make_patterns(*shared, *source);
        const std::scoped_lock lock(shared->mutex);
        shared->one_done(shared->under_way);
    });
}

// Makes the meshes of a column. Runs in an errand.
WorldLoader::NewMeshes WorldLoader::mesh_column(Shared& shared, WorldSource& source, const std::shared_ptr<const Kinds>& known, std::size_t names, const Key& key, const LevelCells& own,
                                                const CellsBeside& beside) {
    NewMeshes fresh{.key = key, .meshes = {}, .problem = {}};
    static const PackedSection unknown(kUnknown);
    try {
        const auto kinds = kinds_for(shared, source, known, names);
        fresh.all_known = kinds->names >= names;
        for (int y = own.box.low.y; y < own.box.low.y + own.box.count.y; ++y) {
            const Int3 here{key.x, y, key.z};
            SectionBlock block{};
            for (std::size_t i = 0; i < kBlock; ++i) {
                block[i] = beside[i % 9] ? &beside[i % 9]->at(here + kBlockSteps[i]) : &unknown;
            }
            Mesh mesh = mesh_section(key.level == 0 ? kinds->near : kinds->far, block);
            if (own.waters) {
                own.waters->lay(mesh, here, key.level);
            }
            if (!mesh.empty()) {
                fresh.bytes += bytes_of(mesh);
                fresh.meshes.emplace_back(y, std::move(mesh));
            }
        }
    } catch (const std::exception& error) {
        fresh.meshes.clear();
        fresh.problem = error.what();
    }
    return fresh;
}

void WorldLoader::ask_column(const Key& key) {
    Column& column = columns_.at(key);
    column.under_way = true;
    column.given_up = false;
    column.outdated = false;
    column.refused = 0;
    column.remakes_asked = remakes_begun_;
    column.changed.clear();
    {
        const std::scoped_lock lock(shared_->mutex);
        state_.under_way = ++shared_->under_way;
        shared_->meshes.reserve(shared_->under_way + shared_->meshes.size());
    }
    // The column's own region, and those beyond its sides and corners: the same one for most.
    const auto cells_at = [&](int x, int z) { return regions_.at(region_of({key.level, x, z})).levels[static_cast<std::size_t>(key.level)].cells; };
    CellsBeside beside{};
    for (int i = 0; i < 9; ++i) {
        beside[static_cast<std::size_t>(i)] = cells_at(key.x + i % 3 - 1, key.z + i / 3 - 1);
    }
    errands_.send([shared = shared_.get(), source = &source_, known = kinds_, names = names_in_play_, key, own = cells_at(key.x, key.z), beside, given_up = &column.given_up, rubbish = std::exchange(rubbish_, {})] {
        const Timed timed("errand: mesh");
        const bool useless = *given_up || shared->is_closing();
        NewMeshes fresh = useless ? NewMeshes{.key = key, .meshes = {}, .problem = {}, .given_up = true} : mesh_column(*shared, *source, known, names, key, *own, beside);
        const std::scoped_lock lock(shared->mutex);
        shared->meshes.push_back(std::move(fresh));
        shared->one_done(shared->under_way);
    });
}

}  // namespace engine

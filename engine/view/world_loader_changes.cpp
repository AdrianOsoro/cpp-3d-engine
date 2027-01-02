// Someone has changed the land: its meshes, and those beside it, are made anew in urgent errands and appear all together.
#include <algorithm>
#include <exception>
#include <functional>
#include <map>
#include <mutex>
#include <utility>

#include "engine/base/profiler.hpp"
#include "engine/view/world_loader_parts.hpp"

namespace engine {

namespace {

constexpr std::size_t kMeshesInAnErrand = 3;  // of a remake: few, so that many threads can help

}  // namespace

void WorldLoader::replace(std::span<const NewSection> sections) {
    if (sections.empty()) {
        return;
    }
    take_kinds();
    for (const NewSection& fresh : sections) {
        for (const CellId id : fresh.cells.kinds()) {
            names_in_play_ = std::max(names_in_play_, id == kUnknown ? std::size_t{0} : id + std::size_t{1});
        }
    }
    std::map<Key, std::vector<NewSection>> by_region;
    for (const NewSection& fresh : sections) {
        by_region[region_of({0, fresh.place.x, fresh.place.z})].push_back(fresh);
    }
    for (const auto& [key, fresh] : by_region) {
        RegionSlot& slot = regions_.at(key);
        SharedCells& cells = slot.levels[0];
        rubbish_.push_back(cells.cells);
        state_.memory -= cells.bytes;
        put_cells(cells, fresh);
        state_.memory += cells.bytes;  // even if that is more than allowed: what someone has built must be seen
        state_.most_memory = std::max(state_.most_memory, state_.memory);
        slot.stale_since = slot.stale.empty() ? frame_ : slot.stale_since;
        slot.changed_in = frame_;
        for (const NewSection& one : fresh) {
            slot.stale.push_back(one.place);
        }
    }
    remake(0, sections);
}

// The old cells stay as they are, for errands that still read them. All sections but the new ones are shared.
void WorldLoader::put_cells(SharedCells& cells, std::span<const NewSection> sections) {
    auto changed = std::make_shared<LevelCells>(*cells.cells);
    int top = changed->box.low.y + changed->box.count.y;
    const int old_top = top;
    for (const NewSection& fresh : sections) {
        top = std::max(top, fresh.place.y + 1);
    }
    if (top > old_top) {
        LevelCells higher{{changed->box.low, {changed->box.count.x, top - changed->box.low.y, changed->box.count.z}}, {}, changed->waters};
        higher.sections.reserve(higher.box.size());
        for (std::size_t i = 0; i < higher.box.size(); ++i) {
            higher.sections.push_back(changed->at(higher.box.place(i)));
        }
        *changed = std::move(higher);
        cells.bytes += (changed->sections.size() - cells.cells->sections.size()) * sizeof(PackedSection);
    }
    std::vector<ReadyColumns::Fresh> fresh_columns;
    for (const NewSection& fresh : sections) {
        PackedSection& to = changed->sections.at(changed->box.index(fresh.place));
        cells.bytes += fresh.cells.bytes().size();
        cells.bytes -= to.bytes().size();
        to = fresh.cells;
        fresh_columns.push_back({fresh.place, &to});
    }
    if (cells.columns) {
        cells.columns = std::make_shared<const ReadyColumns>(cells.columns->with(fresh_columns));
    }
    cells.cells = std::move(changed);
}

// Finds out which meshes the new cells change: their own, and those of the neighbours that they touch, be it only at a corner,
// because their cells still shade there.
void WorldLoader::remake(int level, std::span<const NewSection> sections) {
    std::vector<std::pair<Key, int>> meshes;
    const auto add = [&](Int3 place) {
        const Key key{level, place.x, place.z};
        const auto found = columns_.find(key);
        if (found == columns_.end()) {
            return;
        }
        Column& column = found->second;
        if (column.ready) {
            meshes.emplace_back(key, place.y);
        }
        if (column.under_way && !std::ranges::contains(column.changed, place.y)) {
            column.changed.push_back(place.y);
        }
    };
    for (const NewSection& fresh : sections) {
        const auto reaches = [](int way, int low, int high) { return way == 0 || (way < 0 ? low == 0 : high == kSectionEdge - 1); };
        for (const Int3 step : kBlockSteps) {
            if (reaches(step.x, fresh.low.x, fresh.high.x) && reaches(step.y, fresh.low.y, fresh.high.y) && reaches(step.z, fresh.low.z, fresh.high.z)) {
                add(fresh.place + step);
            }
        }
    }
    std::ranges::sort(meshes);
    meshes.erase(std::ranges::unique(meshes).begin(), meshes.end());
    send_remake(std::move(meshes));
}

void WorldLoader::send_remake(std::vector<std::pair<Key, int>> meshes) {
    if (meshes.empty()) {
        return;
    }
    const std::size_t errands = (meshes.size() + kMeshesInAnErrand - 1) / kMeshesInAnErrand;
    remakes_.push_back({++remakes_begun_, errands, {}, meshes, false, true});
    state_.remaking = remakes_.size();
    {
        const std::scoped_lock lock(shared_->mutex);
        shared_->urgent_under_way += errands;
        shared_->remade.reserve(shared_->urgent_under_way + shared_->remade.size());
    }
    std::vector<std::function<void()>> together;
    for (std::size_t from = 0; from < meshes.size(); from += kMeshesInAnErrand) {
        std::vector<MeshWork> work;
        for (const auto& [key, y] : std::span(meshes).subspan(from, std::min(kMeshesInAnErrand, meshes.size() - from))) {
            const Int3 place{key.x, y, key.z};
            MeshWork& one = work.emplace_back(MeshWork{key, y, {}, nullptr});
            std::ranges::transform(kBlockSteps, one.block.begin(), [&](Int3 step) { return cells_at(key.level, place + step); });
            if (const auto region = regions_.find(region_of({key.level, key.x, key.z})); region != regions_.end() && region->second.levels[static_cast<std::size_t>(key.level)].cells) {
                one.waters = region->second.levels[static_cast<std::size_t>(key.level)].cells->waters;
            }
        }
        together.push_back([shared = shared_.get(), source = &source_, known = kinds_, names = names_in_play_, number = remakes_begun_, work = std::move(work)] {
            const Timed timed("errand: mesh changed land");
            RemadePart part = mesh_again(*shared, *source, known, names, number, work);
            const std::scoped_lock lock(shared->mutex);
            shared->remade.push_back(std::move(part));
            shared->one_done(shared->urgent_under_way);
        });
    }
    errands_.send_all_urgent(std::move(together));
}

// Makes some of the meshes of a remake. Runs in an errand.
WorldLoader::RemadePart WorldLoader::mesh_again(Shared& shared, WorldSource& source, const std::shared_ptr<const Kinds>& known, std::size_t names, std::uint64_t number,
                                                std::span<const MeshWork> work) {
    RemadePart part{number, {}, {}, true};
    try {
        if (!shared.is_closing()) {
            const auto kinds = kinds_for(shared, source, known, names);
            part.all_known = kinds->names >= names;
            for (const MeshWork& one : work) {
                SectionBlock block{};
                std::ranges::transform(one.block, block.begin(), [](const PackedSection& section) { return &section; });
                Mesh mesh = mesh_section(one.key.level == 0 ? kinds->near : kinds->far, block);
                if (one.waters) {
                    one.waters->lay(mesh, {one.key.x, one.y, one.key.z}, one.key.level);
                }
                part.meshes.push_back({one.key, one.y, std::move(mesh)});
            }
        }
    } catch (const std::exception& error) {
        part.meshes.clear();
        part.problem = error.what();
    }
    return part;
}

// Shows the remakes that are complete, in their order. Returns how many bytes went to the painter.
std::size_t WorldLoader::take_remakes() {
    std::size_t uploaded = 0;
    while (!remakes_.empty() && remakes_.front().errands_left == 0) {
        Remake& done = remakes_.front();
        if (done.failed) {
            done.meshes.clear();  // none of it is shown, so that all still fits together
        }
        if (done.failed || !done.all_known) {
            for (const auto& [key, y] : done.wanted) {
                if (const auto found = columns_.find(key); found != columns_.end()) {
                    renew_later(found->second, done.failed ? kTryRemake : kTryAgain);
                }
            }
        }
        const std::size_t before = state_.memory;
        for (Remade& fresh : done.meshes) {
            const auto found = columns_.find(fresh.key);
            if (found == columns_.end() || !found->second.ready || found->second.remakes_before >= done.number) {
                continue;  // let go meanwhile, or made from these cells already
            }
            show_remade(fresh);
        }
        uploaded += state_.memory > before ? state_.memory - before : 0;
        state_.most_memory = std::max(state_.most_memory, state_.memory);
        rubbish_.push_back(std::make_shared<const std::vector<Remade>>(std::move(done.meshes)));
        remakes_.pop_front();
    }
    state_.remaking = remakes_.size();
    return uploaded;
}

// Puts one new mesh in place of the older one. What someone has built must be seen: if the painter has no room for it, the whole
// column gives way to the coarser one until it fits, and the detail far away shrinks for it.
void WorldLoader::show_remade(Remade& fresh) {
    Column& column = columns_.at(fresh.key);
    ++mesh_changes_;
    tree_is_old_ = true;
    if (const auto old = std::ranges::find(column.pieces, fresh.y, &Piece::y); old != column.pieces.end()) {
        painter_.forget(old->mesh);
        state_.memory -= old->bytes;
        column.bytes -= old->bytes;
        column.pieces.erase(old);
    }
    if (fresh.mesh.empty()) {
        return;
    }
    const std::size_t bytes = bytes_of(fresh.mesh);
    try {
        column.pieces.push_back({fresh.y, painter_.keep(fresh.mesh), bytes});
        column.bytes += bytes;
        state_.memory += bytes;
    } catch (const NoRoom& full) {
        painter_is_full(full);
        column.refused = column.bytes + bytes;
        column.outdated = true;
        if (fresh.key.level != kCoarsest) {  // of the coarsest only this one section is missing for a while
            drop(column);
        }
        squeeze();
        changed_ = true;
    }
}

// The column goes on being drawn as it is, and after so many frames it is made anew as a whole.
void WorldLoader::renew_later(Column& column, std::uint64_t frames) {
    column.outdated = true;
    column.try_again = frame_ + frames;
    changed_ = true;
}

}  // namespace engine

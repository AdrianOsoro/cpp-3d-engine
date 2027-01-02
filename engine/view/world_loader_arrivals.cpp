// Takes in what the errands have made, and hands the meshes to the painter.
#include <algorithm>
#include <iterator>
#include <mutex>
#include <utility>

#include "engine/base/profiler.hpp"
#include "engine/view/world_loader_parts.hpp"

namespace engine {

namespace {

constexpr std::uint64_t kLookAgain = 3600;  // frames until one looks again whether there is land where there was none
constexpr std::size_t kMoreAtStart = 4;    // times as many bytes of meshes in a frame. More than that brings the land hardly sooner

}  // namespace

void WorldLoader::take_arrivals() {
    const Timed timed("take what is loaded");
    std::vector<NewRegion> regions = collect();
    changed_ = changed_ || !regions.empty();
    for (NewRegion& fresh : regions) {
        take_region(fresh);
    }
    take_kinds();
    take_meshes();
}

// Fetches what the errands have made since the last frame. The regions are returned; meshes and remakes wait in this object.
std::vector<WorldLoader::NewRegion> WorldLoader::collect() {
    std::vector<NewRegion> regions;
    const std::scoped_lock lock(shared_->mutex);
    std::ranges::move(shared_->meshes, std::back_inserter(arrived_));
    shared_->meshes.clear();
    for (RemadePart& part : shared_->remade) {
        Remake& whole = *std::ranges::find(remakes_, part.number, &Remake::number);
        std::ranges::move(part.meshes, std::back_inserter(whole.meshes));
        --whole.errands_left;
        whole.all_known = whole.all_known && part.all_known;
        if (!part.problem.empty()) {
            tell_once("changed land could not be drawn: " + part.problem);
            whole.failed = true;
        }
    }
    shared_->remade.clear();
    regions.swap(shared_->regions);
    for (std::string& problem : shared_->problems) {
        if (!std::ranges::contains(state_.problems, problem)) {
            state_.problems.push_back(std::move(problem));
        }
    }
    shared_->problems.clear();
    state_.under_way = shared_->under_way;
    return regions;
}

void WorldLoader::take_region(NewRegion& fresh) {
    RegionSlot& slot = regions_.at(fresh.key);
    slot.under_way = false;
    tree_is_old_ = true;
    if (fresh.given_up) {
        ++state_.given_up;
        return;  // if someone came back in the meantime, plan() asks again
    }
    if (fresh.missing && slot.there()) {
        fresh.problem = "it was there and is gone";
    }
    if (!fresh.problem.empty()) {
        slot.try_again = frame_ + kTryAgain;
        slot.missing = !slot.there();  // what is there already stays
        if (fresh.for_all) {
            tell_once(fresh.problem);
        } else {
            tell(fresh.key, fresh.problem);
        }
        return;
    }
    slot.try_again = fresh.missing ? frame_ + kLookAgain : 0;
    slot.refused = 0;
    if (slot.missing && !fresh.missing) {
        renew_beside(fresh.key);
    }
    slot.missing = fresh.missing;
    for (std::size_t level = static_cast<std::size_t>(kept_from(slot.needed)); level < kLevels; ++level) {
        if (!fresh.levels[level].cells || slot.levels[level].cells) {
            continue;
        }
        if (make_room(fresh.levels[level].bytes)) {
            slot.levels[level] = std::move(fresh.levels[level]);
        } else {
            slot.refused = fresh.levels[level].bytes;
        }
    }
}

void WorldLoader::take_meshes() {
    // Handing a mesh to the painter takes time that the frame has to wait for, so only so much at once. At first there are holes wherever one
    // looks, and the errands stand still while much waits here: then it is more, until everything has been there once.
    fills_ = fills_ && !(has_patterns_ && state_.all_there());
    const std::size_t most = rules_.upload_a_frame * (fills_ ? kMoreAtStart : 1);
    std::size_t uploaded = take_remakes(), taken = 0;
    for (; taken < arrived_.size() && (uploaded == 0 || uploaded + arrived_[taken].bytes <= most); ++taken) {
        NewMeshes& fresh = arrived_[taken];
        changed_ = true;
        Column& column = columns_.at(fresh.key);
        column.under_way = false;
        if (fresh.given_up) {
            ++state_.given_up;
            column.outdated = true;
            continue;  // as above
        }
        if (!fresh.problem.empty()) {
            column.try_again = frame_ + kTryAgain;  // meanwhile the older or the coarser one goes on being drawn
            column.outdated = true;
            tell(region_of(fresh.key), fresh.problem);
            continue;
        }
        if (column.ready && !column.changed.empty()) {
            // It is drawn, and since these meshes were asked for its cells have changed: they would show the old ones for a moment.
            column.outdated = true;
            continue;
        }
        if (column.wanted_in != planned_in_ || !make_room(fresh.bytes) || !keep_meshes(column, fresh)) {
            column.outdated = true;
            column.refused = fresh.bytes;
            continue;  // no longer wanted, or no room; if it is still wanted, plan() asks again
        }
        if (!fresh.all_known) {
            renew_later(column, kTryAgain);
        }
        if (!column.changed.empty()) {
            std::vector<std::pair<Key, int>> again;
            for (const int y : std::exchange(column.changed, {})) {
                again.emplace_back(fresh.key, y);
            }
            send_remake(std::move(again));
        }
        uploaded += fresh.bytes;
        rubbish_.push_back(std::make_shared<const std::vector<std::pair<int, Mesh>>>(std::move(fresh.meshes)));
    }
    arrived_.erase(arrived_.begin(), arrived_.begin() + static_cast<std::ptrdiff_t>(taken));
    state_.waiting = arrived_.size();
}

// Hands a column to the painter, in place of its older self if it has one. False if there is no room for it: then the world
// gets by with what fits now, and tries a little more from time to time.
bool WorldLoader::keep_meshes(Column& column, const NewMeshes& fresh) {
    const Timed timed("hand meshes to the painter");
    std::vector<Piece> pieces;
    pieces.reserve(fresh.meshes.size());
    const auto forget = [&](const std::vector<Piece>& all) { std::ranges::for_each(all, [&](const Piece& piece) { painter_.forget(piece.mesh); }); };
    try {
        for (const auto& [y, mesh] : fresh.meshes) {
            pieces.push_back({y, painter_.keep(mesh), bytes_of(mesh)});
        }
    } catch (const NoRoom& full) {
        forget(pieces);
        state_.memory -= fresh.bytes;
        painter_is_full(full);
        return false;
    }
    ++mesh_changes_;
    tree_is_old_ = true;
    forget(column.pieces);
    state_.memory -= column.bytes;
    column.pieces = std::move(pieces);
    column.bytes = fresh.bytes;
    column.ready = true;
    column.remakes_before = column.remakes_asked;
    return true;
}

// Where nothing was known, no wall was drawn. Now that this region has come after all, its neighbours are made anew along it.
void WorldLoader::renew_beside(const Key& region) {
    for (auto& [key, column] : columns_) {
        if (region_of(key) != region) {
            each_region_of(key, [&, &one = column](const Key& other) { one.outdated = one.outdated || other == region; });
        }
    }
}

}  // namespace engine

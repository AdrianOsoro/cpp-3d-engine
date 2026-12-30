#include "engine/view/world_loader.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <utility>

#include "engine/base/profiler.hpp"
#include "engine/view/world_loader_parts.hpp"

namespace engine {

namespace {

constexpr double kPlanEvery = 2;  // metres

}  // namespace

WorldLoader::WorldLoader(WorldSource& source, Painter& painter, Errands& errands, const LoadRules& rules, WorldSave* save)
    : source_(source), painter_(painter), errands_(errands), rules_(rules), save_(save), shared_(std::make_unique<Shared>()) {
    if (rules_.errands == 0) {
        rules_.errands = std::max<std::size_t>(2, 2 * std::size_t{errands.threads()});
    }
    shared_->names = names_.get();
    if (const std::string empty = source.name_of_empty(); !empty.empty()) {
        names_->number(empty);
    }
}

WorldLoader::~WorldLoader() {
    // Errands use what belongs to this object, so it waits for them. Those not yet begun see `closing` and do nothing.
    {
        const std::scoped_lock lock(shared_->mutex);
        shared_->closing = true;
    }
    if (errands_.threads() == 0) {
        while (errands_.run_one()) {
        }
    }
    std::unique_lock lock(shared_->mutex);
    shared_->all_done.wait(lock, [this] { return shared_->under_way == 0 && shared_->urgent_under_way == 0; });
    for (const auto& [key, column] : columns_) {
        for (const Piece& piece : column.pieces) {
            painter_.forget(piece.mesh);
        }
    }
}

void WorldLoader::see(double metres) {
    changed_ = changed_ || metres != rules_.view;
    rules_.view = metres;
}

void WorldLoader::update(Place eye, Vec3 velocity) {
    const Timed timed("load round the player");
    ++frame_;
    for (std::size_t i = 0; i < eyes_.size(); ++i) {
        const double seconds = rules_.ahead * static_cast<double>(i) / static_cast<double>(eyes_.size() - 1);
        eyes_[i] = {eye.x + static_cast<double>(velocity.x) * seconds, eye.y, eye.z + static_cast<double>(velocity.z) * seconds};
    }
    take_arrivals();
    // Looking through all columns takes a while, so only after a few metres or when something has changed.
    const Vec3 moved = eye - planned_at_;
    if (changed_ || std::hypot(moved.x, moved.z) > kPlanEvery || frame_ - planned_in_ > 30) {
        plan_all(eye, velocity);
    }
    ask();
    settle_all();
    try_for_more(eye);
    state_.columns = columns_.size();
    state_.regions = regions_.size();
}

void WorldLoader::tell_once(const std::string& problem) {
    if (!std::ranges::contains(state_.problems, problem)) {
        state_.problems.push_back(problem);
    }
}

void WorldLoader::tell(const Key& region, const std::string& problem) {
    if (told_.insert(region).second) {
        state_.problems.push_back("region " + std::to_string(region.x) + ", " + std::to_string(region.z) + ": " + problem);
    }
}

bool WorldLoader::ends_at(Place at) const {
    const auto region = regions_.find({kCoarsest, floor_div(static_cast<int>(std::floor(at.x)), kRegionEdge), floor_div(static_cast<int>(std::floor(at.z)), kRegionEdge)});
    return region != regions_.end() && region->second.missing;
}

void WorldLoader::near_regions(std::vector<NearRegion>& out) const {
    out.clear();
    for (const auto& [key, slot] : regions_) {
        if (slot.levels[0].cells) {
            out.push_back({key.x, key.z, slot.levels[0].cells, slot.levels[0].columns});
        }
    }
}

void WorldLoader::list_parts(std::vector<LandPart>& regions, std::vector<LandPart>& columns) const {
    regions.clear();
    columns.clear();
    const auto part = [&](const Key& key, const RegionSlot* region, bool coming) {
        const int width = width_of(key.level);
        LandPart out{key.level, {key.x * width, 0, key.z * width}, {(key.x + 1) * width, 0, (key.z + 1) * width}, coming};
        for (int level = 0; region != nullptr && level < kLevels; ++level) {  // the finest one there is fits the land best
            if (const auto& cells = region->levels[static_cast<std::size_t>(level)].cells) {
                out.low.y = cells->box.low.y * width_of(level);
                out.high.y = (cells->box.low.y + cells->box.count.y) * width_of(level);
                break;
            }
        }
        return out;
    };
    for (const auto& [key, slot] : regions_) {
        if (!slot.missing && slot.needed < kLevels) {
            regions.push_back(part(key, &slot, slot.under_way || !slot.levels[kCoarsest].cells));
        }
    }
    for (const auto& [key, column] : columns_) {
        const auto region = regions_.find(region_of(key));
        if (region == regions_.end() || !region->second.missing) {
            columns.push_back(part(key, region == regions_.end() ? nullptr : &region->second, !column.ready));
        }
    }
}

const PackedSection* WorldLoader::near_section(Int3 place) const {
    const auto region = regions_.find(region_of({0, place.x, place.z}));
    if (region == regions_.end() || !region->second.levels[0].cells) {
        return nullptr;
    }
    return &region->second.levels[0].cells->at(place);
}

// What a mesh sees at a place: unknown where nothing is loaded.
PackedSection WorldLoader::cells_at(int level, Int3 place) const {
    const auto region = regions_.find(region_of({level, place.x, place.z}));
    if (region == regions_.end()) {
        return PackedSection(kUnknown);
    }
    const auto& cells = region->second.levels[static_cast<std::size_t>(level)].cells;
    return cells ? cells->at(place) : PackedSection(kUnknown);
}

}  // namespace engine

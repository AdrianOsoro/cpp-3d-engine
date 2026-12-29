#include "engine/view/world_loader.hpp"

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace engine {

namespace {

constexpr int kCoarsest = kLevels - 1;
constexpr double kLeastDetail = 0.1;
constexpr double kPlanEvery = 2;  // metres
constexpr std::uint64_t kLookAgain = 3600;  // frames until one looks again whether there is land where there was none
constexpr std::uint64_t kTryAgain = 600;  // frames after a failure: the file may just have been in the hands of another

int width_of(int level) { return kSectionEdge << level; }

// Cells are kept from one of these levels up, so that a region is read at most three times as one comes closer.
int kept_from(int needed) {
    constexpr std::array<int, kLevels + 1> kFrom{0, 1, 1, 3, 3, kLevels};
    return kFrom[static_cast<std::size_t>(needed)];
}

}  // namespace

struct WorldLoader::Shared {
    std::mutex mutex;  // for the results, the count and `kinds`. Frames wait for it, so it is only ever held for a moment
    std::condition_variable all_done;
    std::vector<NewMeshes> meshes;
    std::vector<NewRegion> regions;
    std::size_t under_way = 0;
    bool closing = false;
    std::shared_ptr<const Kinds> kinds;

    std::mutex names_mutex;  // for the rest. Held while looks are worked out, which can take seconds: never in a frame
    std::unordered_map<std::string, CellId> numbers;
    std::vector<std::string> names;
    std::size_t names_with_looks = 0;
};

WorldLoader::WorldLoader(WorldSource& source, Painter& painter, Errands& errands, const LoadRules& rules)
    : source_(source), painter_(painter), errands_(errands), rules_(rules), shared_(std::make_unique<Shared>()) {
    if (rules_.errands == 0) {
        rules_.errands = std::max<std::size_t>(2, 2 * std::size_t{errands.threads()});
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
    shared_->all_done.wait(lock, [this] { return shared_->under_way == 0; });
    for (const auto& [key, column] : columns_) {
        for (const Piece& piece : column.pieces) {
            painter_.forget(piece.mesh);
        }
    }
}

// As seen from above. Columns are as high as the world, so height does not count.
double WorldLoader::distance(const Key& key, Place from) const {
    const double width = width_of(key.level), x = key.x * width, z = key.z * width;
    return std::hypot(std::max({x - from.x, from.x - (x + width), 0.0}), std::max({z - from.z, from.z - (z + width), 0.0}));
}

double WorldLoader::distance_soon(const Key& key) const {
    return std::min({distance(key, eyes_[0]), distance(key, eyes_[1]), distance(key, eyes_[2])});
}

WorldLoader::Key WorldLoader::region_of(const Key& key) {
    const int columns = 1 << (kCoarsest - key.level);  // along one side of a region
    return {kCoarsest, floor_div(key.x, columns), floor_div(key.z, columns)};
}

std::array<WorldLoader::Key, 4> WorldLoader::children(const Key& key) {
    const int level = key.level - 1, x = 2 * key.x, z = 2 * key.z;
    return {{{level, x, z}, {level, x + 1, z}, {level, x, z + 1}, {level, x + 1, z + 1}}};
}

bool WorldLoader::ends_at(Place at) const {
    const auto region = regions_.find({kCoarsest, floor_div(static_cast<int>(std::floor(at.x)), kRegionEdge), floor_div(static_cast<int>(std::floor(at.z)), kRegionEdge)});
    return region != regions_.end() && region->second.missing;
}

bool WorldLoader::ready(const Key& key) const {
    const auto region = regions_.find(region_of(key));
    if (region != regions_.end() && region->second.missing) {
        return true;  // there is nothing to wait for
    }
    const auto column = columns_.find(key);
    return column != columns_.end() && column->second.ready;
}

bool WorldLoader::splits(const Key& key, double distance, double spare) const {
    return key.level > 0 && distance < rules_.full_detail * state_.detail * (1 << (key.level - 1)) + spare;
}

bool WorldLoader::in_view(const Key& key, const Camera& camera) const {
    constexpr double kLowest = -512, kHighest = 4096;
    const double width = width_of(key.level), x = key.x * width, z = key.z * width;
    return camera.sees(Place{x, kLowest, z} - camera.eye, Place{x + width, kHighest, z + width} - camera.eye);
}

// The regions whose cells a column's mesh depends on: its own, and those that its four sides touch.
template <typename Visit>
void WorldLoader::each_region_of(const Key& key, Visit visit) {
    const Key own = region_of(key);
    visit(own);
    for (const auto& [x, z] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
        if (const Key other = region_of({key.level, key.x + x, key.z + z}); other != own) {
            visit(other);
        }
    }
}

template <typename Visit>
void WorldLoader::each_root(Place middle, double reach, Visit visit) {
    const auto region = [](double v) { return static_cast<int>(std::floor(v / kRegionEdge)); };
    for (int z = region(middle.z - reach); z <= region(middle.z + reach); ++z) {
        for (int x = region(middle.x - reach); x <= region(middle.x + reach); ++x) {
            if (const Key key{kCoarsest, x, z}; distance(key, middle) < reach) {
                visit(key);
            }
        }
    }
}

void WorldLoader::update(Place eye, Vec3 velocity) {
    ++frame_;
    for (std::size_t i = 0; i < eyes_.size(); ++i) {
        const double seconds = rules_.ahead * static_cast<double>(i) / static_cast<double>(eyes_.size() - 1);
        eyes_[i] = {eye.x + static_cast<double>(velocity.x) * seconds, eye.y, eye.z + static_cast<double>(velocity.z) * seconds};
    }
    take_arrivals();
    // Looking through all columns takes a while, so only after a few metres or when something has changed.
    const Vec3 moved = eye - planned_at_;
    if (changed_ || std::hypot(moved.x, moved.z) > kPlanEvery || frame_ - planned_in_ > 30) {
        changed_ = false;
        planned_at_ = eye;
        planned_in_ = frame_;
        for (auto& [key, slot] : regions_) {
            slot.needed = kLevels;
        }
        wishes_.clear();
        const double speed = std::hypot(static_cast<double>(velocity.x), static_cast<double>(velocity.z));
        each_root(eye, rules_.view + rules_.spare + speed * rules_.ahead + kRegionEdge / 2.0, [&](const Key& key) { plan(key); });
        let_go();
    }
    ask();
    if (full_at_ < rules_.memory && frame_ >= try_more_) {  // there may be room again by now
        full_at_ += rules_.memory / 20;
        try_more_ = frame_ + kTryAgain;
    }
    if (state_.detail < 1 && state_.memory < limit() / 10 * 7 && frame_ - squeezed_in_ > 120) {
        state_.detail = std::min(1.0, state_.detail * 1.1);
        squeezed_in_ = frame_;
        changed_ = true;
    }
    state_.columns = columns_.size();
    state_.regions = regions_.size();
}

// Marks what is wanted, from the coarsest column down, and notes what is missing.
void WorldLoader::plan(const Key& key) {
    if (const auto own = regions_.find(region_of(key)); own != regions_.end() && own->second.missing) {
        own->second.needed = std::min(own->second.needed, key.level);
        if (own->second.try_again != 0 && frame_ >= own->second.try_again && !own->second.under_way && !busy()) {
            ask_region(own->first, own->second);
        }
        return;
    }
    each_region_of(key, [&](const Key& region) {
        RegionSlot& slot = regions_[region];
        slot.needed = std::min(slot.needed, key.level);
    });
    Column& column = columns_[key];
    column.wanted_in = planned_in_;
    const double distance = distance_soon(key);
    if (!column.ready) {
        if (!column.under_way && frame_ >= column.try_again && may_fit(column.refused)) {
            // Finer columns by how far within their range they are: 1 is where one begins to be drawn. A whole region that is
            // missing would be a hole, so those go before all others.
            const double begins = rules_.full_detail * state_.detail * (1 << key.level);
            const double urgency = key.level == kCoarsest ? distance / rules_.view - 1000 : distance / begins;
            wishes_.push_back({urgency, key});
        }
        return;
    }
    if (column.outdated && !column.under_way && frame_ >= column.try_again && may_fit(column.refused)) {
        wishes_.push_back({0, key});
    }
    if (key.level == 0) {
        return;
    }
    // Once there, finer columns stay a little longer, so that walking to and fro does not load the same again and again.
    const bool there = columns_.contains(children(key)[0]);
    if (splits(key, distance, rules_.spare * (there ? 2 : 1))) {
        for (const Key& child : children(key)) {
            plan(child);
        }
    }
}

void WorldLoader::drop(Column& column) {
    for (const Piece& piece : column.pieces) {
        painter_.forget(piece.mesh);
    }
    state_.memory -= column.bytes;
    column.pieces.clear();
    column.bytes = 0;
    column.ready = false;
}

void WorldLoader::let_go() {
    std::erase_if(columns_, [&](auto& entry) {
        Column& column = entry.second;
        if (column.wanted_in == planned_in_) {
            return false;
        }
        drop(column);
        return !column.under_way;
    });
    std::erase_if(regions_, [&](auto& entry) {
        RegionSlot& slot = entry.second;
        for (int level = 0; level < kept_from(slot.needed); ++level) {
            SharedCells& cells = slot.levels[static_cast<std::size_t>(level)];
            state_.memory -= cells.bytes;
            if (cells.cells) {
                rubbish_.push_back(std::move(cells.cells));
            }
            cells = {};
        }
        return slot.needed == kLevels && !slot.under_way;
    });
}

bool WorldLoader::make_room(std::size_t bytes) {
    if (state_.memory + bytes <= limit()) {
        state_.memory += bytes;
        state_.most_memory = std::max(state_.most_memory, state_.memory);
        return true;
    }
    squeeze();
    return false;
}

void WorldLoader::squeeze() {
    if (state_.detail > kLeastDetail && frame_ - squeezed_in_ > 10) {  // the last step needs a moment to show
        state_.detail = std::max(kLeastDetail, state_.detail * 0.9);
        squeezed_in_ = frame_;
        changed_ = true;
    }
}

// To read or mesh again what was refused, only to find again that there is no room for it, would be work for nothing. So its
// size is remembered, and it is asked for once that much is free. Until then there has to be less detail.
bool WorldLoader::may_fit(std::size_t bytes) {
    if (bytes == 0 || state_.memory + bytes <= limit()) {
        return true;
    }
    squeeze();
    return false;
}

void WorldLoader::take_arrivals() {
    std::vector<NewRegion> regions;
    std::shared_ptr<const Kinds> kinds;
    {
        const std::scoped_lock lock(shared_->mutex);
        kinds = shared_->kinds;
        std::ranges::move(shared_->meshes, std::back_inserter(arrived_));
        shared_->meshes.clear();
        regions.swap(shared_->regions);
        state_.under_way = shared_->under_way;
    }
    changed_ = changed_ || !regions.empty();
    for (NewRegion& fresh : regions) {
        RegionSlot& slot = regions_.at(fresh.key);
        slot.under_way = false;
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
            continue;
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
    if (kinds != kinds_) {
        kinds_ = kinds;
        painter_.use_materials(kinds_->materials);
    }
    // Handing a mesh to the painter takes time that the frame has to wait for, so only so much at once.
    std::size_t uploaded = 0, taken = 0;
    for (; taken < arrived_.size() && (uploaded == 0 || uploaded + arrived_[taken].bytes <= rules_.upload_a_frame); ++taken) {
        NewMeshes& fresh = arrived_[taken];
        changed_ = true;
        Column& column = columns_.at(fresh.key);
        column.under_way = false;
        if (!fresh.problem.empty()) {
            column.try_again = frame_ + kTryAgain;  // meanwhile the older or the coarser one goes on being drawn
            column.outdated = true;
            tell(region_of(fresh.key), fresh.problem);
            continue;
        }
        if (column.wanted_in != planned_in_ || !make_room(fresh.bytes) || !keep_meshes(column, fresh)) {
            column.outdated = true;
            column.refused = fresh.bytes;
            continue;  // no longer wanted, or no room; if it is still wanted, plan() asks again
        }
        uploaded += fresh.bytes;
        rubbish_.push_back(std::make_shared<const std::vector<std::pair<int, Mesh>>>(std::move(fresh.meshes)));
    }
    arrived_.erase(arrived_.begin(), arrived_.begin() + static_cast<std::ptrdiff_t>(taken));
}

// Hands a column to the painter, in place of its older self if it has one. False if there is no room for it: then the world
// gets by with what fits now, and tries a little more from time to time.
bool WorldLoader::keep_meshes(Column& column, const NewMeshes& fresh) {
    std::vector<Piece> pieces;
    const auto forget = [&](const std::vector<Piece>& all) { std::ranges::for_each(all, [&](const Piece& piece) { painter_.forget(piece.mesh); }); };
    try {
        for (const auto& [y, mesh] : fresh.meshes) {
            pieces.push_back({y, painter_.keep(mesh)});
        }
    } catch (const NoRoom& full) {
        forget(pieces);
        state_.memory -= fresh.bytes;
        full_at_ = state_.memory;
        try_more_ = column.try_again = frame_ + kTryAgain;
        tell_once(full.what());
        return false;
    }
    forget(column.pieces);
    state_.memory -= column.bytes;
    column.pieces = std::move(pieces);
    column.bytes = fresh.bytes;
    column.ready = true;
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

// What waits for the painter counts too, or a slow painter would let the memory fill up.
bool WorldLoader::busy() const { return state_.under_way + arrived_.size() >= rules_.errands; }

void WorldLoader::ask() {
    std::ranges::sort(wishes_, [](const Wish& a, const Wish& b) { return std::pair(a.urgency, a.key) < std::pair(b.urgency, b.key); });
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
WorldLoader::NewRegion WorldLoader::load_region(Shared& shared, WorldSource& source, const Key& key, RegionLevels have, int finest) {
    NewRegion fresh{key, {}, false, {}, false};
    try {
        std::optional<Region> region = source.load(key.x, key.z);
        if (!region) {
            fresh.missing = true;
            return fresh;
        }
        const Box3 box = region->box();
        constexpr int kSections = kRegionEdge / kSectionEdge;
        if (box.low.x != key.x * kSections || box.low.z != key.z * kSections || box.count.x != kSections || box.count.z != kSections) {
            throw std::runtime_error("it does not cover its own 512 by 512 metres");
        }
        std::shared_ptr<const Kinds> kinds;
        std::vector<CellId> new_ids;
        {
            // Every region has numbers of its own for its blocks; in memory one number means the same everywhere.
            const std::scoped_lock lock(shared.names_mutex);
            for (const std::string& name : region->names) {
                const auto [entry, added] = shared.numbers.try_emplace(name, static_cast<CellId>(shared.names.size()));
                if (added) {
                    shared.names.push_back(name);
                }
                new_ids.push_back(entry->second);
            }
            if (shared.names.size() != shared.names_with_looks) {
                fresh.for_all = true;
                const std::vector<Look> looks = source.looks_of(shared.names);
                auto fresh_kinds = std::make_shared<const Kinds>(LookTable(looks), LookTable(far_looks(looks)), source.materials(),
                                                                 std::make_shared<const SolidTable>(looks, source.feels_of(shared.names)));
                shared.names_with_looks = shared.names.size();
                const std::scoped_lock moment(shared.mutex);
                shared.kinds = std::move(fresh_kinds);
                fresh.for_all = false;
            }
            const std::scoped_lock moment(shared.mutex);
            kinds = shared.kinds;
        }
        for (PackedSection& section : region->sections) {
            section = section.renumbered(new_ids);
        }
        auto level = std::make_shared<const LevelCells>(finest_level(*region));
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
    {
        const std::scoped_lock lock(shared_->mutex);
        state_.under_way = ++shared_->under_way;
        shared_->regions.reserve(shared_->under_way + shared_->regions.size());  // so that an errand can always hand over its result
    }
    errands_.send([shared = shared_.get(), source = &source_, key, have = slot.levels, finest = kept_from(slot.needed), rubbish = std::exchange(rubbish_, {})] {
        bool closing = false;
        {
            const std::scoped_lock lock(shared->mutex);
            closing = shared->closing;
        }
        NewRegion fresh = closing ? NewRegion{key, {}, true, {}, false} : load_region(*shared, *source, key, have, finest);
        const std::scoped_lock lock(shared->mutex);
        shared->regions.push_back(std::move(fresh));
        if (--shared->under_way == 0) {
            shared->all_done.notify_all();
        }
    });
}

void WorldLoader::ask_column(const Key& key) {
    Column& column = columns_.at(key);
    column.under_way = true;
    column.outdated = false;
    column.refused = 0;
    {
        const std::scoped_lock lock(shared_->mutex);
        state_.under_way = ++shared_->under_way;
        shared_->meshes.reserve(shared_->under_way + shared_->meshes.size());
    }
    // The column's own region, and those beyond its four sides, as it happens the same one for most.
    const auto cells_at = [&](int x, int z) { return regions_.at(region_of({key.level, x, z})).levels[static_cast<std::size_t>(key.level)].cells; };
    std::array<std::shared_ptr<const LevelCells>, 6> beside{};
    for (std::size_t side = 0; side < 6; ++side) {
        beside[side] = cells_at(key.x + kSideSteps[side].x, key.z + kSideSteps[side].z);
    }
    errands_.send([shared = shared_.get(), kinds = kinds_, key, own = cells_at(key.x, key.z), beside, rubbish = std::exchange(rubbish_, {})] {
        NewMeshes fresh{key, {}, 0, {}};
        bool closing = false;
        {
            const std::scoped_lock lock(shared->mutex);
            closing = shared->closing;
        }
        static const PackedSection unknown(kUnknown);
        try {
            for (int y = own->box.low.y; !closing && y < own->box.low.y + own->box.count.y; ++y) {
                const Int3 here{key.x, y, key.z};
                std::array<const PackedSection*, 6> around{};
                for (std::size_t side = 0; side < 6; ++side) {
                    around[side] = beside[side] ? &beside[side]->at(here + kSideSteps[side]) : &unknown;
                }
                Mesh mesh = mesh_section(key.level == 0 ? kinds->near : kinds->far, own->at(here), around);
                if (!mesh.empty()) {
                    fresh.bytes += mesh.vertices.size() * sizeof(Vertex) + sizeof(Mesh);
                    fresh.meshes.emplace_back(y, std::move(mesh));
                }
            }
        } catch (const std::exception& error) {
            fresh.meshes.clear();
            fresh.problem = error.what();
        }
        const std::scoped_lock lock(shared->mutex);
        shared->meshes.push_back(std::move(fresh));
        if (--shared->under_way == 0) {
            shared->all_done.notify_all();
        }
    });
}

std::vector<WorldLoader::NearRegion> WorldLoader::near_regions() const {
    std::vector<NearRegion> near;
    for (const auto& [key, slot] : regions_) {
        if (slot.levels[0].cells) {
            near.push_back({key.x, key.z, slot.levels[0].cells, slot.levels[0].columns});
        }
    }
    return near;
}

// Finds the columns to draw: the coarsest one that is fine enough for its distance, or the finest that is there.
void WorldLoader::walk(const Key& key, const Camera& camera) {
    const double here = distance(key, camera.eye);
    if (!ready(key)) {
        state_.gaps += in_view(key, camera) ? 1 : 0;  // only a whole region: finer ones are looked at when all are ready
        return;
    }
    if (splits(key, here, 0)) {
        const auto parts = children(key);
        if (std::ranges::all_of(parts, [this](const Key& child) { return ready(child); })) {
            for (const Key& child : parts) {
                walk(child, camera);
            }
            return;
        }
        state_.late += in_view(key, camera) ? 1 : 0;
    }
    if (columns_.contains(key)) {
        drawn_.push_back(key);
    }
}

void WorldLoader::choose(const Camera& camera, std::vector<DrawItem>& items) {
    state_.gaps = state_.late = 0;
    drawn_.clear();
    each_root(camera.eye, rules_.view, [&](const Key& key) { walk(key, camera); });
    std::ranges::sort(drawn_);
    found_.clear();
    for (const Key& key : drawn_) {
        if (!in_view(key, camera)) {
            continue;
        }
        const float cell = static_cast<float>(1 << key.level);
        const double width = width_of(key.level);
        std::uint8_t skirts = 0;
        for (const Side side : {Side::east, Side::west, Side::south, Side::north}) {
            const Int3 step = kSideSteps[index_of(side)];
            const bool same = std::ranges::binary_search(drawn_, Key{key.level, key.x + step.x, key.z + step.z});
            skirts |= static_cast<std::uint8_t>(same ? 0U : 1U << index_of(side));
        }
        for (const Piece& piece : columns_.at(key).pieces) {
            const Place corner{key.x * width, piece.y * width, key.z * width};
            const Vec3 low = corner - camera.eye, high = Place{corner.x + width, corner.y + width, corner.z + width} - camera.eye;
            if (camera.sees(low, high)) {
                const auto gap = [](float a, float b) { return std::max({a, -b, 0.0F}); };
                found_.emplace_back(std::hypot(gap(low.x, high.x), gap(low.y, high.y), gap(low.z, high.z)), DrawItem{piece.mesh, corner, cell, skirts});
            }
        }
    }
    std::ranges::stable_sort(found_, {}, [](const auto& entry) { return entry.first; });
    items.clear();
    for (const auto& entry : found_) {
        items.push_back(entry.second);
    }
}

}  // namespace engine

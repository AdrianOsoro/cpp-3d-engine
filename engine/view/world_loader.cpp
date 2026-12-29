#include "engine/view/world_loader.hpp"

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <exception>
#include <map>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace engine {

namespace {

constexpr int kCoarsest = kLevels - 1;
constexpr int kCasterLevel = 2;  // cells of 4 m, for shadows that are only seen from far away. See WorldLoader::casters
constexpr double kLeastDetail = 0.1;
constexpr double kPlanEvery = 2;  // metres
constexpr std::uint64_t kFirstPause = 30, kLongestPause = 3600;  // frames, see WorldLoader::pause_
constexpr std::uint64_t kFirstGrowth = 120, kLongestGrowth = 7200;
constexpr double kOtherPlace = 64;  // metres; from here on the memory may suffice again
constexpr std::uint64_t kQuiet = 45, kLongestWait = 600;  // frames after a change until the coarser levels follow
constexpr std::size_t kMeshesInAnErrand = 3;              // of a remake: few, so that many threads can help
constexpr std::uint64_t kTryAgain = 600;  // frames after a failure: the file may just have been in the hands of another

std::size_t bytes_of(const Mesh& mesh) { return mesh.vertices.size() * sizeof(Vertex) + sizeof(Mesh); }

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
    std::vector<RemadePart> remade;
    std::vector<Settled> settled;
    std::shared_ptr<const Kinds> kinds;
    std::vector<std::string> problems;
    std::size_t under_way = 0, urgent_under_way = 0;
    bool closing = false;

    std::mutex kinds_mutex;  // held while new kinds are made, which can take seconds: never in a frame
    Names* names = nullptr;

    // At the end of an errand. Whoever waits for the last one may go as soon as the mutex is free.
    void one_done(std::size_t& count) {
        if (--count == 0) {
            all_done.notify_all();
        }
    }
    bool is_closing() {
        const std::scoped_lock lock(mutex);
        return closing;
    }
};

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

void WorldLoader::see(double metres) {
    changed_ = changed_ || metres != rules_.view;
    rules_.view = metres;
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
    settle_all();
    if (state_.detail < 1 && state_.memory < rules_.memory / 10 * 7 && frame_ - squeezed_in_ > std::max(grow_after_, kFirstGrowth)) {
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
        if (own->second.try_again != 0 && frame_ >= own->second.try_again && !own->second.under_way) {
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
        if (!column.under_way) {
            // Finer columns by how far within their range they are: 1 is where one begins to be drawn. A whole region that is
            // missing would be a hole, so those go before all others.
            const double begins = rules_.full_detail * state_.detail * (1 << key.level);
            const double urgency = key.level == kCoarsest ? distance / rules_.view - 1000 : distance / begins;
            wishes_.push_back({urgency, key});
        }
        return;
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
        if (slot.settling || !slot.stale.empty()) {
            return false;
        }
        for (int level = 0; level < kept_from(slot.needed); ++level) {
            SharedCells& cells = slot.levels[static_cast<std::size_t>(level)];
            state_.memory -= cells.bytes;
            if (cells.cells) {
                rubbish_.push_back(std::move(cells.cells));
            }
            cells = {};
        }
        return slot.needed == kLevels && !slot.busy();
    });
}

bool WorldLoader::make_room(std::size_t bytes) {
    if (state_.memory + bytes <= rules_.memory) {
        state_.memory += bytes;
        state_.most_memory = std::max(state_.most_memory, state_.memory);
        return true;
    }
    if (frame_ - squeezed_in_ > 10) {  // the last step needs a moment to show
        state_.detail = std::max(kLeastDetail, state_.detail * 0.9);
        squeezed_in_ = frame_;
        changed_ = true;
        grow_after_ = std::clamp(grow_after_ * 2, kFirstGrowth, kLongestGrowth);
    }
    if (frame_ >= wait_until_) {
        pause_ = std::clamp(pause_ * 2, kFirstPause, kLongestPause);
        wait_until_ = frame_ + pause_;
    }
    memory_at_refusal_ = state_.memory;
    refused_at_ = eyes_[0];
    return false;
}

bool WorldLoader::waits_for_room() {
    if (std::hypot(eyes_[0].x - refused_at_.x, eyes_[0].z - refused_at_.z) > kOtherPlace) {
        pause_ = grow_after_ = wait_until_ = 0;
        refused_at_ = eyes_[0];
    }
    return frame_ < wait_until_ && state_.memory >= memory_at_refusal_;
}

void WorldLoader::take_arrivals() {
    std::vector<NewRegion> regions;
    {
        const std::scoped_lock lock(shared_->mutex);
        std::ranges::move(shared_->meshes, std::back_inserter(arrived_));
        shared_->meshes.clear();
        for (RemadePart& part : shared_->remade) {
            Remake& whole = *std::ranges::find(remakes_, part.number, &Remake::number);
            std::ranges::move(part.meshes, std::back_inserter(whole.meshes));
            --whole.errands_left;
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
    }
    changed_ = changed_ || !regions.empty();
    for (NewRegion& fresh : regions) {
        RegionSlot& slot = regions_.at(fresh.key);
        slot.under_way = false;
        if (!fresh.problem.empty()) {
            slot.try_again = frame_ + kTryAgain;
            slot.missing = !slot.levels[kCoarsest].cells;  // what is there already stays
            if (!std::ranges::contains(state_.problems, fresh.problem)) {
                state_.problems.push_back(fresh.problem);
            }
            continue;
        }
        slot.missing = fresh.missing;
        for (std::size_t level = static_cast<std::size_t>(kept_from(slot.needed)); level < kLevels; ++level) {
            if (fresh.levels[level].cells && !slot.levels[level].cells && make_room(fresh.levels[level].bytes)) {
                slot.levels[level] = std::move(fresh.levels[level]);
            }
        }
    }
    take_kinds();
    // Handing a mesh to the painter takes time that the frame has to wait for, so only so much at once.
    std::size_t uploaded = take_remakes(), taken = 0;
    for (; taken < arrived_.size() && (uploaded == 0 || uploaded + arrived_[taken].bytes <= rules_.upload_a_frame); ++taken) {
        NewMeshes& fresh = arrived_[taken];
        changed_ = true;
        Column& column = columns_.at(fresh.key);
        column.under_way = false;
        if (column.wanted_in != planned_in_ || !make_room(fresh.bytes)) {
            continue;  // no longer wanted, or no room; if it is still wanted, plan() asks again
        }
        for (const auto& [y, mesh] : fresh.meshes) {
            column.pieces.push_back({y, painter_.keep(mesh), bytes_of(mesh)});
        }
        column.bytes = fresh.bytes;
        column.ready = true;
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
}

void WorldLoader::ask() {
    std::ranges::sort(wishes_, [](const Wish& a, const Wish& b) { return std::pair(a.urgency, a.key) < std::pair(b.urgency, b.key); });
    // What waits for the painter counts too, or a slow painter would let the memory fill up.
    const auto busy = [&] { return state_.under_way + arrived_.size() >= rules_.errands; };
    if (!busy()) {
        ask_kinds();
    }
    const bool full = waits_for_room();
    for (const Wish& wish : wishes_) {
        if (busy()) {
            return;
        }
        if (full && wish.key.level != kCoarsest) {
            continue;  // those would leave a hole
        }
        if (const Column& column = columns_.at(wish.key); column.ready || column.under_way) {
            continue;  // since the list was made
        }
        bool all_there = true;
        each_region_of(wish.key, [&](const Key& key) {
            RegionSlot& slot = regions_.at(key);
            if (slot.missing || slot.levels[static_cast<std::size_t>(wish.key.level)].cells) {
                return;
            }
            all_there = false;
            if (!slot.under_way && frame_ >= slot.try_again && !busy()) {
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
    NewRegion fresh{key, {}, false, {}};
    try {
        std::optional<Region> region = source.load(key.x, key.z);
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
        for (const std::string& name : region->names) {
            new_ids.push_back(shared.names->number(name));
        }
        std::shared_ptr<const Kinds> kinds;
        {
            const std::scoped_lock lock(shared.kinds_mutex);
            kinds = make_kinds(shared, source);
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
        fresh.problem = "region " + std::to_string(key.x) + ", " + std::to_string(key.z) + ": " + error.what();
    }
    return fresh;
}

void WorldLoader::ask_region(const Key& key, RegionSlot& slot) {
    slot.under_way = true;
    {
        const std::scoped_lock lock(shared_->mutex);
        state_.under_way = ++shared_->under_way;
    }
    errands_.send([shared = shared_.get(), source = &source_, save = save_, key, have = slot.levels, finest = kept_from(slot.needed), rubbish = std::exchange(rubbish_, {})] {
        NewRegion fresh = shared->is_closing() ? NewRegion{key, {}, true, {}} : load_region(*shared, *source, save, key, have, finest);
        const std::scoped_lock lock(shared->mutex);
        shared->regions.push_back(std::move(fresh));
        shared->one_done(shared->under_way);
    });
}

void WorldLoader::ask_column(const Key& key) {
    Column& column = columns_.at(key);
    column.under_way = true;
    column.remakes_before = remakes_begun_;
    column.changed.clear();
    {
        const std::scoped_lock lock(shared_->mutex);
        state_.under_way = ++shared_->under_way;
    }
    // The column's own region, and those beyond its four sides, as it happens the same one for most.
    const auto cells_at = [&](int x, int z) { return regions_.at(region_of({key.level, x, z})).levels[static_cast<std::size_t>(key.level)].cells; };
    std::array<std::shared_ptr<const LevelCells>, 6> beside{};
    for (std::size_t side = 0; side < 6; ++side) {
        beside[side] = cells_at(key.x + kSideSteps[side].x, key.z + kSideSteps[side].z);
    }
    errands_.send([shared = shared_.get(), source = &source_, known = kinds_, names = names_in_play_, key, own = cells_at(key.x, key.z), beside, rubbish = std::exchange(rubbish_, {})] {
        NewMeshes fresh{key, {}, 0};
        const bool closing = shared->is_closing();
        const auto kinds = closing ? known : kinds_for(*shared, *source, known, names);
        static const PackedSection unknown(kUnknown);
        for (int y = own->box.low.y; !closing && y < own->box.low.y + own->box.count.y; ++y) {
            const Int3 here{key.x, y, key.z};
            std::array<const PackedSection*, 6> around{};
            for (std::size_t side = 0; side < 6; ++side) {
                around[side] = beside[side] ? &beside[side]->at(here + kSideSteps[side]) : &unknown;
            }
            Mesh mesh = mesh_section(key.level == 0 ? kinds->near : kinds->far, own->at(here), around);
            if (!mesh.empty()) {
                fresh.bytes += bytes_of(mesh);
                fresh.meshes.emplace_back(y, std::move(mesh));
            }
        }
        const std::scoped_lock lock(shared->mutex);
        shared->meshes.push_back(std::move(fresh));
        shared->one_done(shared->under_way);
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

// Looks and all else for the names that have none yet. Holds up whoever calls it; kinds_mutex must be held.
std::shared_ptr<const WorldLoader::Kinds> WorldLoader::make_kinds(Shared& shared, WorldSource& source) {
    std::shared_ptr<const Kinds> kinds;
    {
        const std::scoped_lock lock(shared.mutex);
        kinds = shared.kinds;
    }
    std::vector<std::string> names = shared.names->all();
    std::size_t known = kinds ? kinds->names : 0;
    if (kinds && names.size() == known) {
        return kinds;
    }
    while (known < names.size()) {
        for (const std::string& name : source.may_become(std::span(names).subspan(known))) {
            shared.names->number(name);
        }
        known = names.size();
        names = shared.names->all();
    }
    const std::vector<Look> looks = source.looks_of(names);
    kinds = std::make_shared<const Kinds>(LookTable(looks), LookTable(far_looks(looks)), source.materials(), std::make_shared<const SolidTable>(looks, source.feels_of(names)),
                                          source.rules_of(names), std::make_shared<const HandTable>(source.hands_of(names)), names.size());
    const std::scoped_lock lock(shared.mutex);
    shared.kinds = kinds;
    return kinds;
}

// In an errand: kinds that know at least so many names. The frame never makes them, because looks can take seconds.
std::shared_ptr<const WorldLoader::Kinds> WorldLoader::kinds_for(Shared& shared, WorldSource& source, std::shared_ptr<const Kinds> known, std::size_t names) {
    if (known->names >= names) {
        return known;
    }
    try {
        const std::scoped_lock lock(shared.kinds_mutex);
        return make_kinds(shared, source);
    } catch (const std::exception& error) {
        const std::scoped_lock lock(shared.mutex);
        shared.problems.push_back(std::string("no looks for what was changed: ") + error.what());
        return known;  // a cell whose number it does not know looks like nothing
    }
}

// For a name that the game has asked for and nobody has used yet.
void WorldLoader::ask_kinds() {
    const std::size_t names = names_->size();
    if (!kinds_ || kinds_->names >= names || kinds_asked_for_ == names) {
        return;
    }
    kinds_asked_for_ = names;
    {
        const std::scoped_lock lock(shared_->mutex);
        state_.under_way = ++shared_->under_way;
    }
    errands_.send([shared = shared_.get(), source = &source_, known = kinds_, names] {
        if (!shared->is_closing()) {
            kinds_for(*shared, *source, known, names);
        }
        const std::scoped_lock lock(shared->mutex);
        shared->one_done(shared->under_way);
    });
}

void WorldLoader::take_kinds() {
    std::shared_ptr<const Kinds> kinds;
    {
        const std::scoped_lock lock(shared_->mutex);
        kinds = shared_->kinds;
    }
    if (kinds != kinds_) {
        kinds_ = std::move(kinds);
        painter_.use_materials(kinds_->materials);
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

// The old cells stay as they are, for errands that still read them. All sections but the new ones are shared.
void WorldLoader::put_cells(SharedCells& cells, std::span<const NewSection> sections) {
    auto changed = std::make_shared<LevelCells>(*cells.cells);
    int top = changed->box.low.y + changed->box.count.y;
    const int old_top = top;
    for (const NewSection& fresh : sections) {
        top = std::max(top, fresh.place.y + 1);
    }
    if (top > old_top) {
        LevelCells higher{{changed->box.low, {changed->box.count.x, top - changed->box.low.y, changed->box.count.z}}, {}};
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

// Finds out which meshes the new cells change: their own, and those of the neighbours whose side they touch.
void WorldLoader::remake(int level, std::span<const NewSection> sections) {
    std::vector<std::pair<Key, int>> meshes;
    const auto add = [&](Int3 place) {
        const Key key{level, place.x, place.z};
        const auto found = columns_.find(key);
        if (found == columns_.end()) {
            return;
        }
        if (Column& column = found->second; column.ready) {
            meshes.emplace_back(key, place.y);
        } else if (column.under_way && !std::ranges::contains(column.changed, place.y)) {
            column.changed.push_back(place.y);
        }
    };
    for (const NewSection& fresh : sections) {
        add(fresh.place);
        const std::array<bool, 6> touches{fresh.high.x == 31, fresh.low.x == 0, fresh.high.y == 31, fresh.low.y == 0, fresh.high.z == 31, fresh.low.z == 0};  // by Side
        for (std::size_t side = 0; side < 6; ++side) {
            if (touches[side]) {
                add(fresh.place + kSideSteps[side]);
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
    remakes_.push_back({++remakes_begun_, errands, {}});
    state_.remaking = remakes_.size();
    {
        const std::scoped_lock lock(shared_->mutex);
        shared_->urgent_under_way += errands;
    }
    for (std::size_t from = 0; from < meshes.size(); from += kMeshesInAnErrand) {
        std::vector<MeshWork> work;
        for (const auto& [key, y] : std::span(meshes).subspan(from, std::min(kMeshesInAnErrand, meshes.size() - from))) {
            const Int3 place{key.x, y, key.z};
            MeshWork& one = work.emplace_back(MeshWork{key, y, cells_at(key.level, place), {}});
            for (std::size_t side = 0; side < 6; ++side) {
                one.around[side] = cells_at(key.level, place + kSideSteps[side]);
            }
        }
        errands_.send_urgent([shared = shared_.get(), source = &source_, known = kinds_, names = names_in_play_, number = remakes_begun_, work = std::move(work)] {
            RemadePart part{number, {}};
            if (!shared->is_closing()) {
                const auto kinds = kinds_for(*shared, *source, known, names);
                for (const MeshWork& one : work) {
                    std::array<const PackedSection*, 6> around{};
                    std::ranges::transform(one.around, around.begin(), [](const PackedSection& section) { return &section; });
                    part.meshes.push_back({one.key, one.y, mesh_section(one.key.level == 0 ? kinds->near : kinds->far, one.own, around)});
                }
            }
            const std::scoped_lock lock(shared->mutex);
            shared->remade.push_back(std::move(part));
            shared->one_done(shared->urgent_under_way);
        });
    }
}

// Shows the remakes that are complete, in their order. Returns how many bytes went to the painter.
std::size_t WorldLoader::take_remakes() {
    std::size_t uploaded = 0;
    while (!remakes_.empty() && remakes_.front().errands_left == 0) {
        Remake& done = remakes_.front();
        for (Remade& fresh : done.meshes) {
            const auto found = columns_.find(fresh.key);
            if (found == columns_.end() || !found->second.ready || found->second.remakes_before >= done.number) {
                continue;  // let go meanwhile, or made from these cells already
            }
            Column& column = found->second;
            if (const auto old = std::ranges::find(column.pieces, fresh.y, &Piece::y); old != column.pieces.end()) {
                painter_.forget(old->mesh);
                state_.memory -= old->bytes;
                column.bytes -= old->bytes;
                column.pieces.erase(old);
            }
            if (!fresh.mesh.empty()) {
                const std::size_t bytes = bytes_of(fresh.mesh);
                column.pieces.push_back({fresh.y, painter_.keep(fresh.mesh), bytes});
                column.bytes += bytes;
                state_.memory += bytes;
                uploaded += bytes;
            }
        }
        state_.most_memory = std::max(state_.most_memory, state_.memory);
        rubbish_.push_back(std::make_shared<const std::vector<Remade>>(std::move(done.meshes)));
        remakes_.pop_front();
    }
    state_.remaking = remakes_.size();
    return uploaded;
}

// Works out the coarser levels again where level 0 has changed. Runs in an errand.
WorldLoader::Settled WorldLoader::settle(const RegionLevels& have, std::span<const Int3> stale, const LookTable& far, const Key& key) {
    Settled out{key, {}, {}};
    std::shared_ptr<const LevelCells> finer = have[0].cells;
    std::vector<Int3> places(stale.begin(), stale.end());
    for (std::size_t level = 1; level < kLevels; ++level) {
        for (Int3& place : places) {
            place = floor_div(place, 2);
        }
        std::ranges::sort(places);
        places.erase(std::ranges::unique(places).begin(), places.end());
        if (!have[level].cells) {
            finer = std::make_shared<const LevelCells>(coarser_level(*finer, far));  // there was no room to keep it
            continue;
        }
        std::vector<NewSection> fresh;
        for (const Int3 place : places) {
            PackedSection section = coarser_section(*finer, far, place);
            if (section != have[level].cells->at(place)) {
                fresh.push_back({place, std::move(section), {0, 0, 0}, {31, 31, 31}});
            }
        }
        if (fresh.empty()) {
            finer = have[level].cells;
            continue;
        }
        out.levels[level] = have[level];
        put_cells(out.levels[level], fresh);
        finer = out.levels[level].cells;
        for (const NewSection& one : fresh) {
            out.places[level].push_back(one.place);
        }
    }
    return out;
}

void WorldLoader::settle_all() {
    std::vector<Settled> settled;
    {
        const std::scoped_lock lock(shared_->mutex);
        settled.swap(shared_->settled);
    }
    for (Settled& fresh : settled) {
        RegionSlot& slot = regions_.at(fresh.key);
        slot.settling = false;
        changed_ = true;
        for (std::size_t level = 1; level < kLevels; ++level) {
            if (!fresh.levels[level].cells) {
                continue;
            }
            rubbish_.push_back(slot.levels[level].cells);
            state_.memory -= slot.levels[level].bytes;
            slot.levels[level] = std::move(fresh.levels[level]);
            state_.memory += slot.levels[level].bytes;
            std::vector<NewSection> places;
            for (const Int3 place : fresh.places[level]) {
                places.push_back({place, {}, {0, 0, 0}, {31, 31, 31}});
            }
            remake(static_cast<int>(level), places);
        }
    }
    for (auto& [key, slot] : regions_) {
        if (slot.stale.empty() || slot.settling || slot.under_way || (frame_ - slot.changed_in < kQuiet && frame_ - slot.stale_since < kLongestWait)) {
            continue;
        }
        slot.settling = true;
        {
            const std::scoped_lock lock(shared_->mutex);
            state_.under_way = ++shared_->under_way;
        }
        errands_.send([shared = shared_.get(), source = &source_, known = kinds_, names = names_in_play_, key, have = slot.levels, stale = std::exchange(slot.stale, {})] {
            Settled done = shared->is_closing() ? Settled{key, {}, {}} : settle(have, stale, kinds_for(*shared, *source, known, names)->far, key);
            const std::scoped_lock lock(shared->mutex);
            shared->settled.push_back(std::move(done));
            shared->one_done(shared->under_way);
        });
    }
}

std::uint8_t WorldLoader::skirts_of(const Key& key) const {
    std::uint8_t skirts = 0;
    for (const Side side : {Side::east, Side::west, Side::south, Side::north}) {
        const Int3 step = kSideSteps[index_of(side)];
        const bool same = std::ranges::binary_search(drawn_, Key{key.level, key.x + step.x, key.z + step.z});
        skirts |= static_cast<std::uint8_t>(same ? 0U : 1U << index_of(side));
    }
    return skirts;
}

void WorldLoader::choose(const Camera& camera, std::vector<DrawItem>& items) {
    drawn_from_ = camera.eye;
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
        const std::uint8_t skirts = skirts_of(key);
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

void WorldLoader::casters(double coarse_within, std::vector<DrawItem>& items, std::vector<DrawItem>& coarser) {
    items.clear();
    coarser.clear();
    coarse_casters_.clear();
    const auto put = [&](const Key& key, std::uint8_t skirts, std::vector<DrawItem>& to) {
        const double width = width_of(key.level);
        for (const Piece& piece : columns_.at(key).pieces) {
            to.push_back({piece.mesh, {key.x * width, piece.y * width, key.z * width}, static_cast<float>(1 << key.level), skirts});
        }
    };
    for (const Key& key : drawn_) {
        const std::uint8_t skirts = skirts_of(key);
        put(key, skirts, items);
        if (key.level < kCasterLevel) {
            const int columns = 1 << (kCasterLevel - key.level);
            const Key coarse{kCasterLevel, floor_div(key.x, columns), floor_div(key.z, columns)};
            const double width = width_of(coarse.level), x = std::abs((coarse.x + 0.5) * width - drawn_from_.x), z = std::abs((coarse.z + 0.5) * width - drawn_from_.z);
            double y = 0;
            for (const Piece& piece : columns_.at(coarse).pieces) {  // it is there: a coarser column stays as long as any within it
                y = std::max({y, std::abs(piece.y * width - drawn_from_.y), std::abs((piece.y + 1) * width - drawn_from_.y)});
            }
            if (std::hypot(x + width / 2, y, z + width / 2) < coarse_within) {
                coarse_casters_.push_back(coarse);
                continue;
            }
        }
        put(key, skirts, coarser);
    }
    std::ranges::sort(coarse_casters_);
    const auto [from, to] = std::ranges::unique(coarse_casters_);
    coarse_casters_.erase(from, to);
    for (const Key& key : coarse_casters_) {
        put(key, 0, coarser);
    }
}

}  // namespace engine

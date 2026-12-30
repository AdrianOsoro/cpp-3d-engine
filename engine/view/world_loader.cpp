#include "engine/view/world_loader.hpp"

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <exception>
#include <map>
#include <mutex>
#include <stdexcept>
#include <utility>

#include "engine/base/profiler.hpp"

namespace engine {

namespace {

constexpr int kCoarsest = kLevels - 1;
constexpr int kCasterLevel = 2;  // cells of 4 m, for shadows that are only seen from far away. See WorldLoader::casters
constexpr double kPlanEvery = 2;  // metres
constexpr double kBehind = 2;     // see WorldLoader::turned_away
constexpr std::uint64_t kLookAgain = 3600;  // frames until one looks again whether there is land where there was none
constexpr std::uint64_t kFirstGrowth = 120, kLongestGrowth = 7200;  // frames, see WorldLoader::grow_after_
constexpr double kOtherPlace = 64;                                  // metres; from here on the memory may suffice again
constexpr std::uint64_t kQuiet = 45, kLongestWait = 600;  // frames after a change until the coarser levels follow
constexpr std::size_t kMeshesInAnErrand = 3;              // of a remake: few, so that many threads can help
constexpr std::uint64_t kTryRemake = 60;  // frames until changed land that could not be drawn is tried again
constexpr std::uint64_t kTryAgain = 600;  // frames after a failure: the file may just have been in the hands of another

std::size_t bytes_of(const Mesh& mesh) { return mesh.vertices.size() * sizeof(Vertex) + mesh.shading.words().size_bytes() + sizeof(Mesh); }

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

// 1 for what lies straight ahead, kBehind for what lies behind: so many times farther away it counts when it is chosen what to load first.
// Never infinite, for one turns round quicker than land loads.
double WorldLoader::turned_away(const Key& key) const {
    const double half = width_of(key.level) / 2.0, x = key.x * 2 * half + half - eyes_[0].x, z = key.z * 2 * half + half - eyes_[0].z, far = std::hypot(x, z);
    if (far <= 2 * half) {
        return 1;  // one stands in it, or right beside it
    }
    const double ahead = looks_.x == 0 && looks_.z == 0 ? 1 : (x * static_cast<double>(looks_.x) + z * static_cast<double>(looks_.z)) / far;
    return 1 + (kBehind - 1) * (1 - ahead) / 2;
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

// The regions whose cells a column's mesh depends on: its own, and those that it touches at a side or a corner.
template <typename Visit>
void WorldLoader::each_region_of(const Key& key, Visit visit) {
    const Key own = region_of(key);
    visit(own);
    std::array<Key, 9> seen{};
    std::size_t count = 0;
    for (int i = 0; i < 9; ++i) {
        const Key other = region_of({key.level, key.x + i % 3 - 1, key.z + i / 3 - 1});
        if (other != own && !std::ranges::contains(std::span(seen).first(count), other)) {
            seen[count++] = other;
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
        changed_ = false;
        planned_at_ = eye;
        planned_in_ = frame_;
        for (auto& [key, slot] : regions_) {
            slot.needed = kLevels;
        }
        wishes_.clear();
        const double speed = std::hypot(static_cast<double>(velocity.x), static_cast<double>(velocity.z));
        const double reach = rules_.view + rules_.spare + speed * rules_.ahead + kRegionEdge / 2.0;
        // As in plan(): what is there stays a little longer than it is asked for, or walking to and fro would load the edge again and again.
        each_root(eye, reach + rules_.spare, [&](const Key& key) {
            if (distance(key, eye) < reach || columns_.contains(key)) {
                plan(key);
            }
        });
        let_go();
    }
    ask();
    settle_all();
    if (full_at_ < rules_.memory && frame_ >= try_more_) {  // there may be room again by now
        full_at_ += rules_.memory / 20;
        try_more_ = frame_ + kTryAgain;
        grow_after_ = 0;
    }
    if (std::hypot(eye.x - squeezed_at_.x, eye.z - squeezed_at_.z) > kOtherPlace) {
        grow_after_ = 0;
        squeezed_at_ = eye;
    }
    if (state_.detail < 1 && state_.memory < limit() / 10 * 7 && frame_ - squeezed_in_ > std::max(grow_after_, kFirstGrowth)) {
        grew_ = true;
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
            const double away = turned_away(key), urgency = key.level == kCoarsest ? distance * away / rules_.view - 1000 : distance * away / begins;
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
    mesh_changes_ += column.pieces.empty() ? 0 : 1;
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
    if (state_.memory + bytes <= limit()) {
        state_.memory += bytes;
        state_.most_memory = std::max(state_.most_memory, state_.memory);
        return true;
    }
    squeeze();
    return false;
}

void WorldLoader::squeeze() {
    if (state_.detail > LoadState::kLeastDetail && frame_ - squeezed_in_ > 10) {  // the last step needs a moment to show
        state_.detail = std::max(LoadState::kLeastDetail, state_.detail * 0.9);
        squeezed_in_ = frame_;
        changed_ = true;
        squeezed_at_ = eyes_[0];
        if (std::exchange(grew_, false)) {
            grow_after_ = std::clamp(grow_after_ * 2, kFirstGrowth, kLongestGrowth);
        }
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
    const Timed timed("take what is loaded");
    std::vector<NewRegion> regions;
    {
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
    take_kinds();
    // Handing a mesh to the painter takes time that the frame has to wait for, so only so much at once.
    std::size_t uploaded = take_remakes(), taken = 0;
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
    forget(column.pieces);
    state_.memory -= column.bytes;
    column.pieces = std::move(pieces);
    column.bytes = fresh.bytes;
    column.ready = true;
    column.remakes_before = column.remakes_asked;
    return true;
}

void WorldLoader::painter_is_full(const NoRoom& full) {
    full_at_ = state_.memory;
    try_more_ = frame_ + kTryAgain;
    tell_once(full.what());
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
    NewRegion fresh{key, {}, false, {}, false};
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
        for (const std::string& name : region->names) {
            new_ids.push_back(shared.names->number(name));
        }
        std::shared_ptr<const Kinds> kinds;
        {
            const std::scoped_lock lock(shared.kinds_mutex);
            fresh.for_all = true;
            kinds = make_kinds(shared, source);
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
    {
        const std::scoped_lock lock(shared_->mutex);
        state_.under_way = ++shared_->under_way;
        shared_->regions.reserve(shared_->under_way + shared_->regions.size());  // so that an errand can always hand over its result
    }
    errands_.send([shared = shared_.get(), source = &source_, save = save_, key, have = slot.levels, finest = kept_from(slot.needed), rubbish = std::exchange(rubbish_, {})] {
        NewRegion fresh = shared->is_closing() ? NewRegion{key, {}, true, {}, false} : load_region(*shared, *source, save, key, have, finest);
        const std::scoped_lock lock(shared->mutex);
        shared->regions.push_back(std::move(fresh));
        shared->one_done(shared->under_way);
    });
}

void WorldLoader::ask_column(const Key& key) {
    Column& column = columns_.at(key);
    column.under_way = true;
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
    std::array<std::shared_ptr<const LevelCells>, 9> beside{};  // x fastest, then z, each from -1 to 1
    for (int i = 0; i < 9; ++i) {
        beside[static_cast<std::size_t>(i)] = cells_at(key.x + i % 3 - 1, key.z + i / 3 - 1);
    }
    errands_.send([shared = shared_.get(), source = &source_, known = kinds_, names = names_in_play_, key, own = cells_at(key.x, key.z), beside, rubbish = std::exchange(rubbish_, {})] {
        const Timed timed("errand: mesh");
        NewMeshes fresh{key, {}, 0, {}, true};
        const bool closing = shared->is_closing();
        static const PackedSection unknown(kUnknown);
        try {
            const auto kinds = closing ? known : kinds_for(*shared, *source, known, names);
            fresh.all_known = kinds->names >= names;
            for (int y = own->box.low.y; !closing && y < own->box.low.y + own->box.count.y; ++y) {
                const Int3 here{key.x, y, key.z};
                SectionBlock block{};
                for (std::size_t i = 0; i < kBlock; ++i) {
                    block[i] = beside[i % 9] ? &beside[i % 9]->at(here + kBlockSteps[i]) : &unknown;
                }
                Mesh mesh = mesh_section(key.level == 0 ? kinds->near : kinds->far, block);
                if (own->waters) {
                    own->waters->lay(mesh, here, key.level);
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
        const std::scoped_lock lock(shared->mutex);
        shared->meshes.push_back(std::move(fresh));
        shared->one_done(shared->under_way);
    });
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
    const Timed timed("how blocks look");
    const std::vector<Look> looks = source.looks_of(names);
    auto patterns = kinds ? kinds->patterns : std::make_shared<const std::vector<Image>>(source.patterns());
    kinds = std::make_shared<const Kinds>(LookTable(looks), LookTable(far_looks(looks)), source.materials(), source.waters(), std::move(patterns), std::make_shared<const SolidTable>(looks, source.feels_of(names)),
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
        const bool new_patterns = !kinds_ || kinds_->patterns != kinds->patterns;
        kinds_ = std::move(kinds);
        if (new_patterns) {
            painter_.use_patterns(*kinds_->patterns);
        }
        painter_.use_materials(kinds_->materials);
        painter_.use_waters(kinds_->waters);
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
            RemadePart part{number, {}, {}, true};
            try {
                if (!shared->is_closing()) {
                    const auto kinds = kinds_for(*shared, *source, known, names);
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
            const std::scoped_lock lock(shared->mutex);
            shared->remade.push_back(std::move(part));
            shared->one_done(shared->urgent_under_way);
        });
    }
    errands_.send_all_urgent(std::move(together));
}

// The column goes on being drawn as it is, and after so many frames it is made anew as a whole.
void WorldLoader::renew_later(Column& column, std::uint64_t frames) {
    column.outdated = true;
    column.try_again = frame_ + frames;
    changed_ = true;
}

// Puts one new mesh in place of the older one. What someone has built must be seen: if the painter has no room for it, the whole
// column gives way to the coarser one until it fits, and the detail far away shrinks for it.
void WorldLoader::show_remade(Remade& fresh) {
    Column& column = columns_.at(fresh.key);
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

// Works out the coarser levels again where level 0 has changed. Runs in an errand.
WorldLoader::Settled WorldLoader::settle(const RegionLevels& have, std::span<const Int3> stale, const LookTable& far, const Key& key) {
    Settled out{key, {}, {}, {}, {}};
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
        if (!fresh.problem.empty()) {
            tell_once("changed land could not be drawn from afar: " + fresh.problem);
        }
        if (!fresh.stale.empty()) {
            slot.stale.insert(slot.stale.end(), fresh.stale.begin(), fresh.stale.end());
            slot.stale_since = slot.changed_in = frame_;
            slot.settle_from = frame_ + (fresh.problem.empty() ? kTryAgain : kTryRemake);
        }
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
        if (slot.stale.empty() || slot.settling || slot.under_way || frame_ < slot.settle_from || (frame_ - slot.changed_in < kQuiet && frame_ - slot.stale_since < kLongestWait)) {
            continue;
        }
        slot.settling = true;
        {
            const std::scoped_lock lock(shared_->mutex);
            state_.under_way = ++shared_->under_way;
            shared_->settled.reserve(shared_->under_way + shared_->settled.size());
        }
        errands_.send([shared = shared_.get(), source = &source_, known = kinds_, names = names_in_play_, key, have = slot.levels, stale = std::exchange(slot.stale, {})]() mutable {
            const Timed timed("errand: coarser levels of changed land");
            Settled done{key, {}, {}, {}, {}};
            try {
                if (!shared->is_closing()) {
                    const auto kinds = kinds_for(*shared, *source, known, names);
                    done = settle(have, stale, kinds->far, key);
                    if (kinds->names < names) {
                        done.stale = std::move(stale);
                    }
                }
            } catch (const std::exception& error) {
                done.levels = {};
                done.problem = error.what();
                done.stale = std::move(stale);
            }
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
    const Timed timed("choose what to draw");
    drawn_from_ = camera.eye;
    state_.gaps = state_.late = 0;
    drawn_.clear();
    each_root(camera.eye, rules_.view, [&](const Key& key) { walk(key, camera); });
    const float level = std::hypot(camera.forward.x, camera.forward.z);
    looks_ = level > 0.01F ? Vec3{camera.forward.x / level, 0, camera.forward.z / level} : Vec3{};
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
                found_.push_back({std::hypot(gap(low.x, high.x), gap(low.y, high.y), gap(low.z, high.z)), static_cast<std::uint32_t>(found_.size()), {piece.mesh, corner, cell, skirts}});
            }
        }
    }
    // Not stable_sort, which asks for memory in every frame.
    std::ranges::sort(found_, {}, [](const Found& found) { return std::pair(found.distance, found.order); });
    items.clear();
    for (const Found& found : found_) {
        items.push_back(found.item);
    }
}

bool WorldLoader::casters(double coarse_within, std::vector<DrawItem>& items, std::vector<DrawItem>& coarser) {
    constexpr double kStep = 8;  // metres. So far the eye may move before the coarser ones are chosen anew
    if (casters_for_ && casters_for_->mesh_changes == mesh_changes_ && casters_for_->coarse_within == coarse_within && casters_for_->drawn == drawn_ &&
        std::hypot(casters_for_->eye.x - drawn_from_.x, casters_for_->eye.y - drawn_from_.y, casters_for_->eye.z - drawn_from_.z) < kStep) {
        return false;
    }
    casters_for_ = {drawn_, mesh_changes_, coarse_within, drawn_from_};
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
            const auto found = columns_.find(coarse);
            if (found == columns_.end()) {  // still loading, or dropped when memory was scarce: then this one throws its own shadow
                put(key, skirts, coarser);
                continue;
            }
            double y = 0;
            for (const Piece& piece : found->second.pieces) {
                y = std::max({y, std::abs(piece.y * width - drawn_from_.y), std::abs((piece.y + 1) * width - drawn_from_.y)});
            }
            if (std::hypot(x + width / 2, y, z + width / 2) < coarse_within - kStep) {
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
    return true;
}

}  // namespace engine

// When changed land has been quiet for a while, its coarser levels are worked out again, for those who see it from afar.
#include <algorithm>
#include <exception>
#include <mutex>
#include <utility>

#include "engine/base/profiler.hpp"
#include "engine/view/world_loader_parts.hpp"

namespace engine {

namespace {

constexpr std::uint64_t kQuiet = 45, kLongestWait = 600;  // frames after a change until the coarser levels follow

}  // namespace

// Takes in the coarser levels that errands have worked out again, and sends for those of land that has been quiet for a while.
void WorldLoader::settle_all() {
    std::vector<Settled> settled;
    {
        const std::scoped_lock lock(shared_->mutex);
        settled.swap(shared_->settled);
    }
    for (Settled& fresh : settled) {
        take_settled(fresh);
    }
    for (auto& [key, slot] : regions_) {
        if (slot.stale.empty() || slot.settling || slot.under_way || frame_ < slot.settle_from || (frame_ - slot.changed_in < kQuiet && frame_ - slot.stale_since < kLongestWait)) {
            continue;
        }
        ask_settled(key, slot);
    }
}

void WorldLoader::take_settled(Settled& fresh) {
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

void WorldLoader::ask_settled(const Key& key, RegionSlot& slot) {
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

}  // namespace engine

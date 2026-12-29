#include "engine/view/land_changes.hpp"

#include <algorithm>
#include <bit>
#include <iterator>
#include <string>
#include <utility>

#include "engine/base/bytes.hpp"

namespace engine {

const PackedSection* LandChanges::section(Int3 place) const {
    const auto fresh = std::ranges::lower_bound(fresh_, place, {}, &NewSection::place);
    return fresh != fresh_.end() && fresh->place == place ? &fresh->cells : loader_.near_section(place);
}

std::uint64_t LandChanges::hash_of(CellId id) {
    while (name_hashes_.size() <= id) {
        const std::string name = loader_.names().name(static_cast<CellId>(name_hashes_.size()));
        name_hashes_.push_back(checksum(Bytes(name.begin(), name.end())));
    }
    return name_hashes_[id];
}

std::size_t LandChanges::carry_out(std::span<const Deed> deeds) {
    const std::shared_ptr<const CellRules> rules = loader_.rules();
    Outcome outcome = do_deeds([this](Int3 place) { return section(place); }, rules.get(), deeds, step_, limits_, jobs_);
    for (NewSection& changed : outcome.sections) {
        auto at = std::ranges::lower_bound(fresh_, changed.place, {}, &NewSection::place);
        if (at != fresh_.end() && at->place == changed.place) {
            // Both boxes together: the loader has seen neither.
            at->cells = std::move(changed.cells);
            at->low = {std::min(at->low.x, changed.low.x), std::min(at->low.y, changed.low.y), std::min(at->low.z, changed.low.z)};
            at->high = {std::max(at->high.x, changed.high.x), std::max(at->high.y, changed.high.y), std::max(at->high.z, changed.high.z)};
        } else {
            at = fresh_.insert(at, std::move(changed));
        }
        land_.replace(at->place, at->cells);
    }
    std::size_t good = 0;
    for (std::size_t i = 0; i < deeds.size(); ++i) {
        const std::span<const Change> deed = outcome.deed(i);
        if (!deed.empty()) {
            past_.emplace_back(deed.begin(), deed.end());
            ++good;
        }
    }
    for (; past_.size() > kRemembered; ++first_past_) {
        past_.pop_front();
    }
    const auto mix = [this](std::uint64_t value) { fingerprint_ = std::rotl((fingerprint_ ^ value) * 0x9e3779b97f4a7c15U, 29); };
    for (const Change& change : outcome.done) {
        mix(change.step);
        mix(static_cast<std::uint64_t>(static_cast<std::uint32_t>(change.cell.x)) << 32 | static_cast<std::uint32_t>(change.cell.z));
        mix(static_cast<std::uint32_t>(change.cell.y));
        mix(hash_of(change.before));
        mix(hash_of(change.after));
    }
    done_.insert(done_.end(), outcome.done.begin(), outcome.done.end());
    return good;
}

DeedNumber LandChanges::change(std::span<const Change> deed) {
    const Deed one(deed.begin(), deed.end());
    return carry_out({&one, 1}) == 1 ? last() : 0;
}

std::size_t LandChanges::change_all(std::span<const Deed> deeds) { return carry_out(deeds); }

std::span<const Change> LandChanges::done(DeedNumber number) const {
    return number >= first_past_ && number <= last() ? std::span<const Change>(past_[number - first_past_]) : std::span<const Change>();
}

DeedNumber LandChanges::undo(DeedNumber number) {
    const std::span<const Change> deed = done(number);
    return deed.empty() ? 0 : change(undo_of(deed));
}

void LandChanges::end_step() {
    if (!done_.empty()) {
        if (WorldSave* const save = loader_.save()) {
            save->note(done_, loader_.names());
        }
        loader_.replace(fresh_);
        land_.update(loader_);
        fresh_.clear();
        done_.clear();
    }
    ++step_;
}

}  // namespace engine

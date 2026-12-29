#include "engine/change/changes.hpp"

#include <algorithm>
#include <ranges>

namespace engine {

namespace {

std::uint16_t index_in_section(Int3 cell) { return static_cast<std::uint16_t>(cell_index(cell.x & 31, cell.y & 31, cell.z & 31)); }

}  // namespace

Deed undo_of(std::span<const Change> done) {
    Deed deed;
    deed.reserve(done.size());
    for (const Change& change : std::views::reverse(done)) {  // a cell may have been changed twice
        deed.push_back({change.cell, change.before, change.after, 0});
    }
    return deed;
}

CellsNow::Section& CellsNow::section_of(Int3 cell) {
    const Int3 place{cell.x >> 5, cell.y >> 5, cell.z >> 5};  // rounds down, left of zero too
    if (last_ != nullptr && place == last_place_) {
        return *last_;
    }
    const auto [entry, added] = open_.try_emplace(place);
    if (added) {
        entry->second.packed = sections_(place);
        entry->second.reader = entry->second.packed != nullptr ? SectionReader(*entry->second.packed) : SectionReader(PackedSection(kUnknown));
    }
    last_ = &entry->second;
    last_place_ = place;
    return *last_;
}

CellId CellsNow::at(Int3 cell) {
    const Section& section = section_of(cell);
    const std::uint16_t index = index_in_section(cell);
    if (!section.changed.empty()) {
        if (const auto changed = section.changed.find(index); changed != section.changed.end()) {
            return changed->second;
        }
    }
    return section.reader.at(index);
}

class DeedWorker {
public:
    DeedWorker(const SectionSource& sections, const CellRules* rules, std::uint64_t step, const ChangeLimits& limits) : cells_(sections), rules_(rules), step_(step), limits_(limits) {}

    // Adds to `done` what was changed, or leaves it and the cells as they were.
    void carry_out(const Deed& deed, std::vector<Change>& done) {
        const std::size_t start = done.size();
        bool good = std::ranges::all_of(deed, [&](const Change& change) { return make(change, done); });
        const std::size_t asked = done.size();
        for (std::size_t i = start; good && rules_ != nullptr && i < done.size(); ++i) {
            more_.clear();
            const Change change = done[i];  // a copy: `done` grows
            rules_->follow(change, cells_, more_);
            good = std::ranges::all_of(more_, [&](const Change& next) { return make(next, done); }) && done.size() - asked <= limits_.most_followers;
        }
        if (!good) {
            for (; done.size() > start; done.pop_back()) {
                set(done.back().cell, done.back().before);
            }
        }
    }

    std::vector<NewSection> new_sections(Jobs& jobs) {
        std::vector<std::pair<Int3, const CellsNow::Section*>> touched;
        for (const auto& [place, section] : cells_.open_) {
            if (std::ranges::any_of(section.changed, [&](const auto& entry) { return section.reader.at(entry.first) != entry.second; })) {
                touched.emplace_back(place, &section);
            }
        }
        std::ranges::sort(touched, {}, [](const auto& entry) { return entry.first; });
        std::vector<NewSection> out(touched.size());
        jobs.for_each(touched.size(), [&](std::size_t i) {
            const auto& [place, section] = touched[i];
            thread_local Cells cells;
            section->packed->unpack(cells);
            Int3 low{31, 31, 31}, high{0, 0, 0};
            for (const auto& [index, id] : section->changed) {
                if (cells[index] == id) {
                    continue;  // changed there and back
                }
                cells[index] = id;
                const Int3 p{index & 31, index >> 10, index >> 5 & 31};
                low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
                high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
            }
            out[i] = {place, PackedSection::pack(cells), low, high};
        });
        return out;
    }

private:
    void set(Int3 cell, CellId id) { cells_.section_of(cell).changed[index_in_section(cell)] = id; }
    bool make(const Change& change, std::vector<Change>& done) {
        const CellId now = cells_.at(change.cell);
        if (now == kUnknown || change.after == kUnknown || change.cell.y >= limits_.top || (change.before != kUnknown && change.before != now)) {
            return false;
        }
        if (now != change.after) {
            set(change.cell, change.after);
            done.push_back({change.cell, change.after, now, step_});
        }
        return true;
    }

    CellsNow cells_;
    const CellRules* rules_;
    std::uint64_t step_;
    ChangeLimits limits_;
    std::vector<Change> more_;
};

Outcome do_deeds(const SectionSource& sections, const CellRules* rules, std::span<const Deed> deeds, std::uint64_t step, const ChangeLimits& limits, Jobs& jobs) {
    Outcome out;
    DeedWorker worker(sections, rules, step, limits);
    out.ends.reserve(deeds.size());
    for (const Deed& deed : deeds) {
        worker.carry_out(deed, out.done);
        out.ends.push_back(out.done.size());
    }
    out.sections = worker.new_sections(jobs);
    return out;
}

}  // namespace engine

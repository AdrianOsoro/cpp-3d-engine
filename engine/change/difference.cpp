#include "engine/change/difference.hpp"

#include <algorithm>
#include <span>
#include <stdexcept>
#include <string>
#include <unordered_map>

#include "engine/base/bytes.hpp"
#include "engine/voxel/cell_map.hpp"

namespace engine::saved {

Both merged(const Difference& difference) {
    if (difference.since.empty()) {
        return difference.packed;
    }
    thread_local Cells now, before;
    difference.packed.now.unpack(now);
    difference.packed.before.unpack(before);
    std::vector<std::uint16_t> misfits = difference.misfits;
    for (const Since& change : difference.since) {
        // Only the first change of a cell met the land itself. So does one where an older change was never put in.
        const bool misfit = std::erase(misfits, change.index) > 0;
        if (now[change.index] == kAsBefore || misfit) {
            before[change.index] = change.before;
        }
        now[change.index] = change.now;
    }
    return {PackedSection::pack(now), PackedSection::pack(before)};
}

std::vector<std::uint16_t> left_after(const Difference& difference, std::vector<std::uint16_t> misfits) {
    for (const Since& change : difference.since) {
        std::erase(misfits, change.index);
    }
    return misfits;
}
std::vector<std::uint16_t> left_after(const Difference& difference) { return left_after(difference, difference.misfits); }

std::uint64_t checksum_of(const Region& region) {
    ByteWriter all;
    for (const int number : {region.low.x, region.low.y, region.low.z, region.high.x, region.high.y, region.high.z}) {
        all.signed_number(number);
    }
    for (const std::string& name : region.names) {
        all.text(name);
    }
    for (const PackedSection& section : region.sections) {
        all.number(section.same_everywhere() ? std::uint64_t{section.everywhere()} : checksum(section.bytes()));
    }
    return std::max<std::uint64_t>(checksum(all.view()), 1);
}

Misfits put_into(Region& region, const PackedSections& sections, const Names& names, bool another) {
    Misfits misfits;
    if (sections.empty()) {
        return misfits;
    }
    // Someone may have built higher than the region was.
    const Box3 old = region.box();
    int top = old.low.y + old.count.y;
    for (const auto& [place, both] : sections) {
        top = std::max(top, place.y + 1);
    }
    if (top > old.low.y + old.count.y) {
        Region higher{region.low, {region.high.x, top * kSectionEdge, region.high.z}, std::move(region.names), {}, std::move(region.notes)};
        const Box3 box = higher.box();
        higher.sections.resize(box.size());
        for (std::size_t i = 0; i < old.size(); ++i) {
            higher.sections[box.index(old.place(i))] = std::move(region.sections[i]);
        }
        region = std::move(higher);
    }
    std::unordered_map<std::string, CellId> known;
    for (std::size_t i = 0; i < region.names.size(); ++i) {
        known.emplace(region.names[i], static_cast<CellId>(i));
    }
    std::unordered_map<CellId, CellId> number_of;
    const auto in_region = [&](CellId id) {
        const auto [entry, added] = number_of.try_emplace(id);
        if (added) {
            const std::string name = names.name(id);
            if (region.names.size() >= kUnknown) {
                throw std::runtime_error("the region has too many names");
            }
            const auto [place, fresh] = known.try_emplace(name, static_cast<CellId>(region.names.size()));
            if (fresh) {
                region.names.push_back(name);
            }
            entry->second = place->second;
        }
        return entry->second;
    };
    const Box3 box = region.box();
    // What the land has at a place, as one of the save's names would be called there. Does not add names to the region.
    const auto is_there = [&](CellId there, CellId wanted) {
        const auto found = wanted == kUnknown ? known.end() : known.find(names.name(wanted));
        return wanted == kUnknown || (found != known.end() && found->second == there);
    };
    thread_local Cells changed, before, cells;
    for (const auto& [place, both] : sections) {
        const bool below = !box.contains(place);  // the region does not reach so deep any more
        both.now.unpack(changed);
        both.before.unpack(before);
        if (!below) {
            region.sections[box.index(place)].unpack(cells);
        }
        for (std::size_t i = 0; i < kSectionCells; ++i) {
            if (changed[i] == kAsBefore) {
                continue;
            }
            if (below || (another && !is_there(cells[i], before[i]))) {
                misfits[place].push_back(static_cast<std::uint16_t>(i));
            } else {
                cells[i] = in_region(changed[i]);
            }
        }
        if (!below) {
            region.sections[box.index(place)] = PackedSection::pack(cells);
        }
    }
    // The words on a sign go with the sign.
    std::erase_if(region.notes, [&](const Note& note) {
        const Int3 place = floor_div(note.at, kSectionEdge), in = note.at - place * kSectionEdge;
        const auto found = std::ranges::lower_bound(sections, place, {}, [](const auto& entry) { return entry.first; });
        const auto index = static_cast<std::uint16_t>(cell_index(in.x, in.y, in.z));
        if (found == sections.end() || found->first != place || SectionReader(found->second.now).at(index) == kAsBefore) {
            return false;
        }
        const auto misfit = misfits.find(place);
        return misfit == misfits.end() || !std::ranges::contains(misfit->second, index);
    });
    return misfits;
}

}  // namespace engine::saved

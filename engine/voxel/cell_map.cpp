#include "engine/voxel/cell_map.hpp"

#include <algorithm>
#include <stdexcept>

namespace engine {

// The layout of the bytes is described in section.cpp; whoever made the PackedSection has checked it.
SectionReader::SectionReader(const PackedSection& section) : everywhere_(section.everywhere()) {
    if (section.same_everywhere()) {
        return;
    }
    const ByteView bytes = section.bytes();
    const bool runs = bytes[0] == 1;
    bits_ = bytes[1];
    palette_ = bytes.data() + 4;
    body_ = palette_ + std::size_t{2} * static_cast<std::size_t>(bytes[2] | bytes[3] << 8);
    if (!runs) {
        return;
    }
    auto marks = std::make_shared<Marks>();
    const std::size_t step = bits_ / std::size_t{8} + 1;
    std::size_t first = 0, mark = 0;
    for (std::size_t run = 0; mark < marks->run.size(); ++run) {
        const std::size_t end = first + body_[run * step + step - 1] + 1;
        for (; mark < marks->run.size() && mark * kMarkEvery < end; ++mark) {
            marks->run[mark] = static_cast<std::uint16_t>(run);
            marks->before[mark] = static_cast<std::uint8_t>(mark * kMarkEvery - first);
        }
        first = end;
    }
    marks_ = std::move(marks);
}

CellId SectionReader::in_runs(std::size_t index) const {
    const std::size_t mark = index / kMarkEvery, step = bits_ / std::size_t{8} + 1;
    const std::uint8_t* run = body_ + marks_->run[mark] * step;
    std::size_t left = marks_->before[mark] + index % kMarkEvery;  // cells to go from the start of this run
    while (left > run[step - 1]) {
        left -= run[step - 1] + std::size_t{1};
        run += step;
    }
    return entry(bits_ == 8 ? run[0] : static_cast<std::size_t>(run[0] | run[1] << 8));
}

ReadyColumns::ReadyColumns(const Box3& where, std::span<const PackedSection> all) : box(where) {
    if (all.size() != box.size()) {
        throw std::invalid_argument("the sections do not fill their box");
    }
    const auto height = static_cast<std::size_t>(box.count.y);
    columns.reserve(static_cast<std::size_t>(box.count.x) * static_cast<std::size_t>(box.count.z));
    for (std::size_t i = 0; i < all.size(); i += height) {
        Column& column = columns.emplace_back(Column{box.low.y, {}});
        column.sections.reserve(height);
        for (const PackedSection& section : all.subspan(i, height)) {
            column.sections.emplace_back(section);
        }
    }
}

std::size_t ReadyColumns::bytes() const {
    std::size_t sum = 0;
    for (const Column& column : columns) {
        sum += sizeof(Column) + column.sections.size() * sizeof(SectionReader);
        for (const SectionReader& section : column.sections) {
            sum += section.extra_bytes();
        }
    }
    return sum;
}

void CellMap::add(std::shared_ptr<const ReadyColumns> columns) {
    for (std::size_t i = 0; i < columns->columns.size(); ++i) {
        const Int3 place = columns->box.place(i * static_cast<std::size_t>(columns->box.count.y));
        // Points at the column, and keeps all of them for as long as one is in use.
        columns_.insert_or_assign(key(place.x, place.z), std::shared_ptr<const Column>(columns, &columns->columns[i]));
    }
}

void CellMap::remove(const Box3& box) {
    for (int z = 0; z < box.count.z; ++z) {
        for (int x = 0; x < box.count.x; ++x) {
            columns_.erase(key(box.low.x + x, box.low.z + z));
        }
    }
}

bool CellMap::replace(Int3 section, const PackedSection& by) {
    const auto found = columns_.find(key(section.x, section.z));
    if (found == columns_.end()) {
        return false;
    }
    const int y = section.y - found->second->low;
    if (y < 0 || static_cast<std::size_t>(y) >= found->second->sections.size()) {
        return false;
    }
    // A column of its own from now on: whoever made the old one may still hold it.
    auto changed = std::make_shared<Column>(*found->second);
    changed->sections[static_cast<std::size_t>(y)] = SectionReader(by);
    found->second = std::move(changed);
    return true;
}

}  // namespace engine

#include "engine/voxel/cell_map.hpp"

#include <algorithm>
#include <atomic>
#include <stdexcept>

namespace engine {

// The layout of the bytes is described in section.cpp; whoever made the PackedSection has checked it.
bool SectionReader::find_bytes(const PackedSection& section) {
    everywhere_ = section.everywhere();
    if (section.same_everywhere()) {
        return false;
    }
    const ByteView bytes = section.bytes();
    bits_ = bytes[1];
    palette_ = bytes.data() + 4;
    body_ = palette_ + std::size_t{2} * static_cast<std::size_t>(bytes[2] | bytes[3] << 8);
    return bytes[0] == 1;
}

CellsInOrder::CellsInOrder(const PackedSection& section) : runs_(plain_.find_bytes(section)), step_(plain_.bits_ / std::size_t{8} + 1), next_(plain_.body_) {}

SectionReader::SectionReader(const PackedSection& section) {
    if (!find_bytes(section)) {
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
        auto column = std::make_shared<Column>(Column{box.low.y, {}});
        column->sections.reserve(height);
        for (const PackedSection& section : all.subspan(i, height)) {
            column->sections.emplace_back(section);
        }
        columns.push_back(std::move(column));
    }
}

namespace {

// The column with another section in it. The old one stays as it is: someone may still be reading it.
std::shared_ptr<const ReadyColumns::Column> with_section(const ReadyColumns::Column& old, int y, const PackedSection& section) {
    const auto at = static_cast<std::size_t>(y - old.low);
    auto changed = std::make_shared<ReadyColumns::Column>(old);
    changed->sections.resize(std::max(changed->sections.size(), at + 1));  // of air
    changed->sections[at] = SectionReader(section);
    return changed;
}

}  // namespace

ReadyColumns ReadyColumns::with(std::span<const Fresh> sections) const {
    ReadyColumns out = *this;
    for (const Fresh& fresh : sections) {
        const Int3 d = fresh.place - box.low;
        if (d.x < 0 || d.z < 0 || d.y < 0 || d.x >= box.count.x || d.z >= box.count.z) {
            throw std::out_of_range("the section does not belong to these columns");
        }
        auto& column = out.columns[static_cast<std::size_t>(d.z) * static_cast<std::size_t>(box.count.x) + static_cast<std::size_t>(d.x)];
        column = with_section(*column, fresh.place.y, *fresh.section);
        out.box.count.y = std::max(out.box.count.y, d.y + 1);
    }
    return out;
}

std::size_t ReadyColumns::bytes() const {
    std::size_t sum = 0;
    for (const auto& column : columns) {
        sum += sizeof(Column) + column->sections.size() * sizeof(SectionReader);
        for (const SectionReader& section : column->sections) {
            sum += section.extra_bytes();
        }
    }
    return sum;
}

std::uint64_t CellMap::next_revision() {
    static std::atomic<std::uint64_t> last = 0;
    return ++last;
}

void CellMap::add(const std::shared_ptr<const ReadyColumns>& columns) {
    revision_ = next_revision();
    for (std::size_t i = 0; i < columns->columns.size(); ++i) {
        const Int3 place = columns->box.place(i * static_cast<std::size_t>(columns->box.count.y));
        columns_.insert_or_assign(key(place.x, place.z), Loaded{columns->columns[i], revision_});
    }
}

void CellMap::remove(const Box3& box) {
    revision_ = next_revision();
    for (int z = 0; z < box.count.z; ++z) {
        for (int x = 0; x < box.count.x; ++x) {
            columns_.erase(key(box.low.x + x, box.low.z + z));
        }
    }
}

bool CellMap::replace(Int3 section, const PackedSection& by) {
    const auto found = columns_.find(key(section.x, section.z));
    if (found == columns_.end() || section.y < found->second.column->low) {
        return false;
    }
    revision_ = next_revision();
    found->second = {with_section(*found->second.column, section.y, by), revision_};
    return true;
}

}  // namespace engine

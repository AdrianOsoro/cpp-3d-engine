// "What is in this cell?", asked millions of times a second by everything that moves. The sections stay packed as they are;
// only sections made of runs get a small list of marks, so that the run of a cell is found without reading from the start.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <unordered_map>
#include <vector>

#include "engine/voxel/region_file.hpp"
#include "engine/voxel/section.hpp"

namespace engine {

// Reads single cells of a packed section, whose bytes must live as long as this.
class SectionReader {
public:
    SectionReader() = default;  // all empty
    explicit SectionReader(const PackedSection& section);

    CellId at(std::size_t index) const {  // see cell_index()
        if (body_ == nullptr) {
            return everywhere_;
        }
        if (marks_) {
            return in_runs(index);
        }
        if (bits_ == 16) {
            return entry(static_cast<std::size_t>(body_[2 * index] | body_[2 * index + 1] << 8));
        }
        const std::size_t bit = index * bits_;
        return entry(static_cast<std::size_t>(body_[bit >> 3] >> (bit & 7)) & ((std::size_t{1} << bits_) - 1));
    }
    std::size_t extra_bytes() const { return marks_ ? sizeof(Marks) : 0; }

private:
    friend class CellsInOrder;
    bool find_bytes(const PackedSection& section);  // true: it is made of runs
    static constexpr std::size_t kMarkEvery = 128;
    struct Marks {
        std::array<std::uint16_t, kSectionCells / kMarkEvery> run;    // the run that holds cell number i * kMarkEvery
        std::array<std::uint8_t, kSectionCells / kMarkEvery> before;  // how many cells of that run come before it
    };
    CellId entry(std::size_t place) const { return static_cast<CellId>(palette_[2 * place] | palette_[2 * place + 1] << 8); }
    CellId in_runs(std::size_t index) const;

    const std::uint8_t* body_ = nullptr;
    const std::uint8_t* palette_ = nullptr;
    std::shared_ptr<const Marks> marks_;
    CellId everywhere_ = kEmpty;
    std::uint8_t bits_ = 0;
};

// Reads some cells of a packed section, each at the place of the one before or behind it. That needs no marks, so it is made at once.
// Its bytes must live as long as this.
class CellsInOrder {
public:
    explicit CellsInOrder(const PackedSection& section);

    CellId at(std::size_t index) {
        if (!runs_) {
            return plain_.at(index);
        }
        while (index >= end_) {
            end_ += next_[step_ - 1] + std::size_t{1};
            next_ += step_;
        }
        const std::uint8_t* const run = next_ - step_;
        return plain_.entry(step_ == 2 ? run[0] : static_cast<std::size_t>(run[0] | run[1] << 8));
    }

private:
    SectionReader plain_;
    bool runs_ = false;
    std::size_t step_ = 0, end_ = 0;  // bytes of a run; the place behind the run before next_
    const std::uint8_t* next_ = nullptr;
};

// Columns of sections made ready for a map. That takes some 25 ms for a region of 512 x 512 m, so it is done where no frame
// waits for it. The sections' bytes must live as long as this.
struct ReadyColumns {
    struct Column {
        int low = 0;
        std::vector<SectionReader> sections;
    };
    ReadyColumns(const Box3& box, std::span<const PackedSection> sections);
    // Another set, in which these sections are new; the old columns are shared. A column grows if it has to be higher.
    struct Fresh {
        Int3 place;
        const PackedSection* section;
    };
    ReadyColumns with(std::span<const Fresh> sections) const;
    std::size_t bytes() const;

    Box3 box;
    std::vector<std::shared_ptr<const Column>> columns;  // x fastest, then z
};

// All cells that are loaded, over the borders of sections and regions. It copies no cells: the owner keeps the sections, and
// tells the map before it lets go of them.
class CellMap {
public:
    // The sections of a region (or of any part of the world that is loaded whole from bottom to top), laid out as in Box3 and
    // numbered with the world's own list of names. Above the box all is empty; below it and beside it nothing is known.
    void add(const std::shared_ptr<const ReadyColumns>& columns);
    void add(const Box3& box, std::span<const PackedSection> sections) { add(std::make_shared<const ReadyColumns>(box, sections)); }
    void add(const Region& region) { add(region.box(), region.sections); }
    void remove(const Box3& box);
    // After a change of one section. Over the top of what is there a column grows; false if there is no such column, or
    // the section lies below it.
    bool replace(Int3 section, const PackedSection& by);
    // Another number after every change, and never the same one for two maps, so that whoever remembers what was in a cell knows
    // whether that still holds. Never 0.
    std::uint64_t revision() const { return revision_; }
    // The revision in which this column of sections became what it is now; 0 if it is not loaded.
    std::uint64_t revision_of(int x, int z) const {
        const auto found = columns_.find(key(x, z));
        return found == columns_.end() ? 0 : found->second.since;
    }

private:
    friend class CellReader;
    using Column = ReadyColumns::Column;
    static std::uint64_t key(int x, int z) { return std::uint64_t{static_cast<std::uint32_t>(x)} << 32 | static_cast<std::uint32_t>(z); }
    const Column* column(int x, int z) const {
        const auto found = columns_.find(key(x, z));
        return found == columns_.end() ? nullptr : found->second.column.get();
    }

    static std::uint64_t next_revision();

    struct Loaded {
        std::shared_ptr<const Column> column;
        std::uint64_t since = 0;
    };
    std::unordered_map<std::uint64_t, Loaded> columns_;
    std::uint64_t revision_ = next_revision();
};

// Asks a map. It remembers the columns it was in last, so that neighbouring cells come quickly: each thread needs its own, and
// a new one after the map has changed. Making one costs next to nothing.
class CellReader {
public:
    explicit CellReader(const CellMap& map) : map_(&map) {}

    std::uint64_t revision() const { return map_->revision(); }
    // kUnknown where nothing is loaded.
    CellId at(Int3 cell) {
        const int x = cell.x >> 5, z = cell.z >> 5;  // rounds down, left of zero too
        // Two by two columns: whatever is less than 32 cells wide never needs more, and they never push each other out.
        Kept& kept = kept_[static_cast<std::size_t>((x & 1) | (z & 1) << 1)];
        if (!kept.filled || kept.x != x || kept.z != z) {
            kept = {x, z, true, map_->column(x, z)};
        }
        if (kept.column == nullptr) {
            return kUnknown;
        }
        const int y = (cell.y >> 5) - kept.column->low;
        if (y < 0) {
            return kUnknown;
        }
        if (static_cast<std::size_t>(y) >= kept.column->sections.size()) {
            return kEmpty;
        }
        return kept.column->sections[static_cast<std::size_t>(y)].at(cell_index(cell.x & 31, cell.y & 31, cell.z & 31));
    }

private:
    struct Kept {
        int x = 0, z = 0;
        bool filled = false;
        const CellMap::Column* column = nullptr;
    };
    const CellMap* map_;
    std::array<Kept, 4> kept_{};
};

}  // namespace engine

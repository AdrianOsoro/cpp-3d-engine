// A piece of a world in memory and as a file. Sections can be loaded one at a time. Numbers in the file are little-endian:
//   "VOXR", u32 version, u32 length of the head, u64 checksum of the head;
//   the head: i32 x3 low, i32 x3 high, u32 number of names, each name as u16 length and text,
//             for each section (y fastest, then x, then z) u32 length and u64 checksum. Length 0 means that all cells are
//             the same: the number then stands in place of the checksum,
//             and u32 length and u64 checksum of the notes;
//   then the sections' bytes (see section.cpp), one after another, and the notes.
#pragma once

#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include "engine/base/files.hpp"
#include "engine/base/ints.hpp"
#include "engine/voxel/section.hpp"

namespace engine {

// Something a cell holds besides its number, such as the words on a sign. Only the game knows how to read it.
struct Note {
    Int3 at;
    Bytes what;
    friend bool operator==(const Note&, const Note&) = default;
};

struct Region {
    Int3 low, high;  // the cells it covers, `high` not included. They need not be multiples of 32.
    std::vector<std::string> names;  // what each number means
    std::vector<PackedSection> sections;
    std::vector<Note> notes;

    // Which sections it has, counted in whole sections from the middle of the world. Cells outside low..high are empty.
    static Box3 sections_between(Int3 low, Int3 high) {
        const Int3 first = floor_div(low, kSectionEdge);
        return {first, ceil_div(high, kSectionEdge) - first};
    }
    Box3 box() const { return sections_between(low, high); }
    friend bool operator==(const Region&, const Region&) = default;
};

// An open file, of which only the head has been read. Several threads may use it at once.
class RegionFile {
public:
    explicit RegionFile(const std::filesystem::path& path);

    Int3 low() const { return low_; }
    Int3 high() const { return high_; }
    Box3 box() const { return box_; }
    const std::vector<std::string>& names() const { return names_; }
    PackedSection section(Int3 place) const;  // place in sections, within box()
    std::vector<Note> notes() const;
    Region everything() const;

private:
    struct Part {
        std::uint64_t from = 0;
        std::uint32_t length = 0;
        std::uint64_t sum = 0;
    };
    Bytes read(const Part& part, const char* what) const;

    InputFile file_;
    Int3 low_, high_;
    Box3 box_;
    std::vector<std::string> names_;
    std::vector<Part> parts_;
    Part notes_;
};

// Both throw std::runtime_error, saying what is wrong.
void save_region(const std::filesystem::path& path, const Region& region);
inline Region load_region(const std::filesystem::path& path) { return RegionFile(path).everything(); }

// Several regions as one, so that they are meshed without a seam. Below a region nothing is known, above it all is empty; so
// it is too where the regions leave a gap.
Region join_regions(std::span<const Region> regions);

}  // namespace engine
